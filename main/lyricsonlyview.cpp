#include "lyricsonlyview.h"
#include "playericons.h"
#include "frostedglass.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QPixmap>
#include <QPainter>
#include <QTextLayout>
#include <algorithm>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>
#include <limits>

namespace {
// Cache the shaped rows. Only the highlight edge changes during a line.
class SingingLabel final : public QLabel
{
public:
    void setFill(double characters)
    {
        if (characters == edge) return;
        edge = characters;
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (edge < 0 || text().isEmpty()) return QLabel::paintEvent(event);
        if (rows.text() != text() || rows.font() != font() || cachedWidth != width()) {
            cachedWidth = width();
            rows.setText(text());
            rows.setFont(font());
            rows.setCacheEnabled(true);
            QTextOption option(Qt::AlignHCenter);
            option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            rows.setTextOption(option);
            rows.beginLayout();
            totalHeight = 0;
            while (true) {
                auto row = rows.createLine();
                if (!row.isValid()) break;
                row.setLineWidth(width());
                row.setPosition({0, totalHeight});
                totalHeight += row.height();
            }
            rows.endLayout();
        }
        QPainter painter(this);
        painter.translate(0, (height() - totalHeight) / 2);
        const QColor normal = palette().color(QPalette::WindowText);
        painter.setPen(normal);
        rows.draw(&painter, {});
        painter.setPen(normal.lightness() > 128 ? QColor("#c5a7ff") : QColor("#7543c4"));
        for (int i = 0; i < rows.lineCount(); ++i) {
            const auto row = rows.lineAt(i);
            if (edge <= row.textStart()) break;
            const int end = row.textStart() + row.textLength();
            const int index = qMin(int(edge), end);
            qreal x = row.cursorToX(index);
            if (index < end) x += (edge - index) * (row.cursorToX(index + 1) - x);
            const bool rtl = text().isRightToLeft();
            painter.setClipRect(QRectF(rtl ? x : 0, row.y(), rtl ? width() - x : x, row.height()));
            row.draw(&painter, {});
        }
    }

private:
    QTextLayout rows;
    int cachedWidth = -1;
    qreal totalHeight = 0;
    double edge = -1;
};

class TrackLabel final : public QLabel
{
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(contentsRect(), Qt::AlignLeft | Qt::AlignVCenter,
                         fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
    }
};

QString timeLabel(qint64 ms)
{
    const qint64 seconds = ms / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QLabel *plainLabel(const QString &name)
{
    auto *label = new QLabel;
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    return label;
}

void showText(QLabel *label, const QString &text)
{
    if (label->text() != text) label->setText(text);
    const bool visible = !text.isEmpty();
    if (label->isHidden() == visible) label->setVisible(visible);
}
}

LyricsViewOptions LyricsViewOptions::load()
{
    QSettings settings("MusicPlayer", "MusicPlayer");
    settings.beginGroup("lyricsOnly");
    return {qBound(22, settings.value("fontSize", 34).toInt(), 56),
            settings.value("dark", false).toBool(), settings.value("surrounding", true).toBool(),
            settings.value("translation", true).toBool(), settings.value("useAi", false).toBool()};
}

void LyricsViewOptions::save() const
{
    QSettings settings("MusicPlayer", "MusicPlayer");
    settings.beginGroup("lyricsOnly");
    settings.setValue("fontSize", fontSize);
    settings.setValue("dark", dark);
    settings.setValue("surrounding", surrounding);
    settings.setValue("translation", translation);
    settings.setValue("useAi", useAi);
}

LyricsOnlyView::LyricsOnlyView(QWidget *parent) : QWidget(parent)
{
    setObjectName("lyricsOnlyPage");
    setAttribute(Qt::WA_OpaquePaintEvent);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 16, 24, 12);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    m_cover = plainLabel("focusCover");
    m_cover->setFixedSize(62, 62);
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setAccessibleName(tr("歌曲封面"));
    m_cover->hide();
    auto *songInfo = new QVBoxLayout;
    songInfo->setSpacing(3);
    m_title = new TrackLabel;
    m_title->setObjectName("focusTitle");
    m_title->setTextFormat(Qt::PlainText);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status = new TrackLabel;
    m_status->setObjectName("focusStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    songInfo->addWidget(m_title);
    songInfo->addWidget(m_status);
    m_pickLyrics = new QPushButton(tr("选择歌词"));
    m_searchLyrics = new QPushButton(tr("查找歌词"));
    m_searchLyrics->setObjectName("focusPrimary");
    m_searchLyrics->setToolTip(tr("搜索在线歌词或编辑当前歌词"));
    m_searchLyrics->setEnabled(false);
    m_settings = new QPushButton;
    m_settings->setAccessibleName(tr("歌词设置"));
    m_settings->setToolTip(tr("歌词设置"));
    m_settings->setFixedSize(34, 34);
    m_settings->setObjectName("focusSettings");
    header->setSpacing(8);
    auto *sleeve = new QWidget;
    sleeve->setFixedSize(m_cover->size());
    sleeve->setObjectName("focusSleeve");
    sleeve->setAttribute(Qt::WA_StyledBackground);
    m_cover->setParent(sleeve);
    header->addWidget(sleeve);
    header->addLayout(songInfo, 1);
    header->addWidget(m_searchLyrics);
    header->addWidget(m_pickLyrics);
    header->addWidget(m_settings);
    layout->addLayout(header);

    auto *reading = new QVBoxLayout;
    reading->setSpacing(10);
    auto *above = new QWidget;
    auto *below = new QWidget;
    above->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    below->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    auto *aboveLayout = new QVBoxLayout(above);
    auto *belowLayout = new QVBoxLayout(below);
    aboveLayout->setContentsMargins(0, 0, 0, 0);
    belowLayout->setContentsMargins(0, 0, 0, 0);
    belowLayout->setSpacing(5);
    const auto line = [](const QString &name) {
        QLabel *label = name == "focusCurrent" ? new SingingLabel : new QLabel;
        label->setObjectName(name);
        label->setTextFormat(Qt::PlainText);
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        return label;
    };
    m_previous = line("focusNeighbor");
    m_current = line("focusCurrent");
    m_translation = line("focusTranslation");
    m_next = line("focusNeighbor");
    aboveLayout->addStretch(1);
    aboveLayout->addWidget(m_previous);
    belowLayout->addWidget(m_translation);
    belowLayout->addWidget(m_next);
    belowLayout->addStretch(1);
    reading->addWidget(above, 1);
    reading->addWidget(m_current);
    reading->addWidget(below, 1);
    layout->addLayout(reading, 1);

    auto *positionRow = new QHBoxLayout;
    m_elapsed = plainLabel("focusClock");
    m_duration = plainLabel("focusClock");
    m_duration->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_progress = new QSlider(Qt::Horizontal);
    m_progress->setObjectName("focusProgress");
    m_progress->setAccessibleName(tr("播放进度"));
    m_progress->setTracking(false);
    positionRow->addWidget(m_elapsed);
    positionRow->addWidget(m_progress, 1);
    positionRow->addWidget(m_duration);
    layout->addLayout(positionRow);

    auto *controls = new QHBoxLayout;
    m_prevTrack = new QPushButton;
    m_nextTrack = new QPushButton;
    m_play = new QPushButton;
    m_prevTrack->setAccessibleName(tr("上一首"));
    m_nextTrack->setAccessibleName(tr("下一首"));
    for (auto *btn : {m_prevTrack, m_play, m_nextTrack}) {
        int side = btn == m_play ? 50 : 38;
        btn->setFixedSize(side, side);
        btn->setIconSize(QSize(24, 24));
        btn->setObjectName(btn == m_play ? "focusPlay" : "focusSkip");
        btn->setToolTip(btn->accessibleName());
    }
    connect(m_prevTrack, &QPushButton::clicked, this, &LyricsOnlyView::previousRequested);
    connect(m_nextTrack, &QPushButton::clicked, this, &LyricsOnlyView::nextRequested);
    m_playbackRate = new QComboBox;
    m_playbackRate->setMinimumWidth(72);
    m_playbackRate->setAccessibleName(tr("播放倍速"));
    m_playbackRate->setToolTip(tr("改变音频的播放倍速"));
    for (const qreal rate : {0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0})
        m_playbackRate->addItem(tr("%1×").arg(rate), rate);
    m_playbackRate->setCurrentIndex(m_playbackRate->findData(1.0));
    m_source = plainLabel("focusStatus");
    m_source->setFixedSize(24,24);
    m_timingToggle = new QPushButton(tr("歌词校准"));
    m_timingToggle->setCheckable(true);
    auto *left = new QHBoxLayout;
    left->setSpacing(6);
    left->addWidget(m_playbackRate);
    left->addWidget(m_source);
    auto *sourceText = plainLabel("focusStatus");
    sourceText->setText(tr("跟随系统播放"));
    left->addWidget(sourceText);
    sourceText->hide();
    m_sourceText = sourceText;
    left->addStretch();
    controls->addLayout(left, 1);
    controls->addWidget(m_prevTrack);
    controls->addWidget(m_play);
    controls->addWidget(m_nextTrack);
    auto *right = new QHBoxLayout;
    right->addStretch();
    right->addWidget(m_timingToggle);
    controls->addLayout(right, 1);
    for (auto *button : {m_searchLyrics, m_pickLyrics, m_settings, m_prevTrack,
                         m_play, m_nextTrack, m_timingToggle})
        button->setCursor(Qt::PointingHandCursor);
    layout->addLayout(controls);

    m_timingPanel = new QWidget;
    m_timingPanel->setObjectName("focusTiming");
    auto *timingRow = new QHBoxLayout(m_timingPanel);
    timingRow->setContentsMargins(9, 5, 9, 5);
    m_advance = new QSpinBox;
    m_advance->setRange(-30000, 30000);
    m_advance->setSingleStep(100);
    m_advance->setSuffix(tr(" ms"));
    m_advance->setKeyboardTracking(false);
    m_advance->setToolTip(tr("正值让歌词提前，负值让歌词延后。"));
    auto *offsetLabel = new QLabel(tr("歌词提前"));
    offsetLabel->setBuddy(m_advance);
    m_lyricSpeed = new QSpinBox;
    m_lyricSpeed->setRange(50, 200);
    m_lyricSpeed->setSuffix(tr("%"));
    m_lyricSpeed->setValue(100);
    m_lyricSpeed->setKeyboardTracking(false);
    m_lyricSpeed->setToolTip(tr("100% 使用歌词原速度。调高可修正越播越慢的歌词。"));
    auto *speedLabel = new QLabel(tr("歌词速度"));
    speedLabel->setBuddy(m_lyricSpeed);
    auto *reset = new QPushButton(tr("恢复原时间"));
    timingRow->addWidget(offsetLabel);
    timingRow->addWidget(m_advance);
    timingRow->addSpacing(8);
    timingRow->addWidget(speedLabel);
    timingRow->addWidget(m_lyricSpeed);
    timingRow->addStretch();
    timingRow->addWidget(reset);
    layout->addWidget(m_timingPanel);
    m_timingPanel->hide();

    connect(m_settings, &QPushButton::clicked, this, &LyricsOnlyView::settingsRequested);
    connect(m_searchLyrics, &QPushButton::clicked, this, &LyricsOnlyView::searchLyricsRequested);
    connect(m_pickLyrics, &QPushButton::clicked, this, &LyricsOnlyView::pickLyricsRequested);
    connect(m_play, &QPushButton::clicked, this, &LyricsOnlyView::playbackRequested);
    connect(m_timingToggle, &QPushButton::toggled, m_timingPanel, &QWidget::setVisible);
    connect(m_playbackRate, &QComboBox::activated, this, [this](int index) {
        emit playbackRateRequested(m_playbackRate->itemData(index).toDouble());
    });
    connect(m_progress, &QSlider::sliderMoved, this, [this](int value) { m_elapsed->setText(timeLabel(value)); });
    connect(m_progress, &QSlider::sliderReleased, this, [this] { emit seekRequested(m_progress->sliderPosition()); });
    connect(m_progress, &QSlider::actionTriggered, this, [this](int action) {
        if (!m_progress->isSliderDown() && action != QAbstractSlider::SliderMove)
            emit seekRequested(m_progress->sliderPosition());
    });
    const auto updateTiming = [this] { emit timingRequested({m_advance->value(), m_lyricSpeed->value()}); };
    connect(m_advance, &QSpinBox::valueChanged, this, updateTiming);
    connect(m_lyricSpeed, &QSpinBox::valueChanged, this, updateTiming);
    connect(reset, &QPushButton::clicked, this, [this] { emit timingRequested({}); });

    applyOptions(LyricsViewOptions::load());
    setSong({}, {}, {}, {});
    updatePlayback(0, 0, false, false, false, false, 1, {});
}

void LyricsOnlyView::applyOptions(LyricsViewOptions options)
{
    m_options = options;
    invalidatePlayback();
    m_current->setMinimumHeight(options.fontSize + 6);
    const QColor ink(options.dark ? "#e3daff" : "#57478c");
    m_settings->setIcon(PlayerIcons::icon(PlayerIcons::Sliders, ink));
    m_searchLyrics->setIcon(PlayerIcons::icon(PlayerIcons::Search, Qt::white));
    m_pickLyrics->setIcon(PlayerIcons::icon(PlayerIcons::Folder, ink));
    m_prevTrack->setIcon(PlayerIcons::icon(PlayerIcons::Previous, ink));
    m_nextTrack->setIcon(PlayerIcons::icon(PlayerIcons::Next, ink));
    m_source->setPixmap(PlayerIcons::icon(PlayerIcons::Wave, ink).pixmap(22,22));
    setStyleSheet(QStringLiteral(R"(
        QWidget#lyricsOnlyPage { background:transparent; }
        QLabel { background: transparent; color: %2; }
        QWidget#focusSleeve { border-image:url(:/ui/record.svg); }
        QLabel#focusTitle { font-size: 17px; font-weight: 700; }
        QLabel#focusStatus, QLabel#focusClock { color: %3; font-size: 11px; }
        QLabel#focusCurrent { color: %2; font-size: %4px; font-weight: 700; }
        QLabel#focusPlaceholder { color: %3; font-size: 19px; }
        QLabel#focusNeighbor { color: %3; font-size: 16px; }
        QLabel#focusTranslation { color: %3; font-size: 13px; }
        QPushButton, QComboBox, QSpinBox { background: %5; color: %2; border: 1px solid %6;
            border-radius: 15px; padding: 5px 10px; min-height: 20px; }
        QPushButton:hover { border-color: %7; }
        QPushButton:checked, QPushButton#focusPrimary { color: white; background: %7; border-color: %7; }
        QPushButton:disabled, QComboBox:disabled { background: %1; color: %3; border-color: %6; }
        QPushButton#focusSettings { padding: 0; min-height:32px; min-width:32px; border-radius: 16px; }
        QPushButton#focusPlay, QPushButton#focusPrimary:enabled {
            color: white; background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #9878ff,stop:1 #6445eb);
            border: none;
        }
        QPushButton#focusPlay { padding: 0; min-height:50px; min-width:50px; border-radius: 25px; }
        QPushButton#focusPlay:hover, QPushButton#focusPrimary:hover { background: #785aff; }
        QPushButton#focusSkip { border:none; padding:0; min-height:38px; background:transparent; border-radius:19px; }
        QPushButton#focusSkip:hover { background: %6; }
        QPushButton#focusPrimary:disabled { background:%6; color:%3; border: none; }
        QComboBox::down-arrow, QSpinBox::down-arrow { image:url(:/ui/down.svg); width:12px; height:12px; }
        QSpinBox::up-arrow { image:url(:/ui/up.svg); width:12px; height:12px; }
        QSpinBox::down-button, QSpinBox::up-button { border:none; width:24px; subcontrol-origin: border; }
        QSpinBox::up-button { subcontrol-position:top right; }
        QSpinBox::down-button { subcontrol-position:bottom right; }
        QComboBox::drop-down { border:none; width:23px; }
        QComboBox QAbstractItemView { background:%5; color:%2; selection-background-color:%7; }
        QWidget#focusTiming { background: %5; border: 1px solid %6; border-radius: 8px; }
        QSlider#focusProgress::groove:horizontal { background: %6; height: 4px; border-radius: 2px; }
        QSlider#focusProgress::sub-page:horizontal { background: %7; border-radius: 2px; }
        QSlider#focusProgress::handle:horizontal { background: %7; width: 10px; margin: -3px 0; border-radius: 5px; }
    )").arg(options.dark ? "#171521" : "#f7f5fc", options.dark ? "#f4efff" : "#291d43",
            options.dark ? "#c1b5d4" : "#716681", QString::number(options.fontSize),
            options.dark ? "rgba(43,39,66,175)" : "rgba(255,255,255,165)", options.dark ? "rgba(255,255,255,52)" : "rgba(112,95,170,52)",
            options.dark ? "#9777ff" : "#7959ee"));
}

void LyricsOnlyView::setSong(const QString &song, const QString &lyricsPath, const QString &matchStatus, LyricTiming timing)
{
    if (m_title->toolTip() != song || m_lyricsPath != lyricsPath || m_advance->value() != timing.advanceMs ||
        m_lyricSpeed->value() != timing.speedPercent) {
        invalidatePlayback();
    }
    m_lyricsPath = lyricsPath;
    m_hasSong = !song.isEmpty();
    m_hasLyrics = !lyricsPath.isEmpty();
    m_title->setText(m_hasSong ? song : tr("纯歌词"));
    m_title->setToolTip(song);
    showText(m_status, !m_hasLyrics ? matchStatus : tr("%1 · %2").arg(matchStatus, QFileInfo(lyricsPath).fileName()));
    m_status->setToolTip(m_hasLyrics ? lyricsPath : matchStatus);
    m_searchLyrics->setEnabled(m_hasSong);
    m_pickLyrics->setEnabled(m_hasSong);
    m_pickLyrics->setText(m_hasLyrics ? tr("更换歌词") : tr("选择歌词"));
    m_timingToggle->setEnabled(m_hasLyrics);
    m_timingPanel->setEnabled(m_hasLyrics);
    if (!m_hasLyrics) m_timingToggle->setChecked(false);
    const QSignalBlocker offsetBlocker(m_advance);
    const QSignalBlocker speedBlocker(m_lyricSpeed);
    m_advance->setValue(timing.advanceMs);
    m_lyricSpeed->setValue(timing.speedPercent);
}

void LyricsOnlyView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    FrostedGlass::paint(painter, rect(), m_backdrop, m_options.dark);
}

void LyricsOnlyView::setCover(const QImage &cover)
{
    if (cover.cacheKey() == m_coverKey) return;
    m_coverKey = cover.cacheKey();
    m_backdrop = FrostedGlass::blur(cover);
    emit backdropChanged(m_backdrop);
    update();
    if (cover.isNull()) {
        m_cover->clear();
        m_cover->hide();
        return;
    }
    const qreal pixelRatio = devicePixelRatioF();
    QPixmap pixmap(m_cover->size() * pixelRatio);
    pixmap.setDevicePixelRatio(pixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath mask;
    mask.addRoundedRect(m_cover->rect(), 12, 12);
    painter.setClipPath(mask);
    const int side = qMin(cover.width(), cover.height());
    painter.drawImage(m_cover->rect(), cover, QRect((cover.width()-side)/2, (cover.height()-side)/2, side, side));
    painter.end();
    m_cover->setPixmap(pixmap);
    m_cover->show();
}

bool LyricsOnlyView::PlaybackUpdate::operator==(const PlaybackUpdate &other) const
{
    return lineIndex == other.lineIndex && duration == other.duration &&
        secondWithoutLyrics == other.secondWithoutLyrics && rate == other.rate &&
        hasTimeline == other.hasTimeline && localControls == other.localControls &&
        canSeek == other.canSeek && playing == other.playing;
}

void LyricsOnlyView::updatePlayback(qint64 position, qint64 duration, bool hasTimeline, bool localControls,
                                   bool canSeek, bool playing, qreal rate, const QJsonObject &line)
{
    if (!hasTimeline) static_cast<SingingLabel *>(m_current)->setFill(-1);
    const int lineIndex = line.value("index").toInt(-1);
    const PlaybackUpdate update{lineIndex, duration, !m_hasLyrics && hasTimeline ? position / 1000 : -1,
        rate, hasTimeline, localControls, canSeek, playing};
    if (m_lastUpdate && *m_lastUpdate == update) return;
    m_lastUpdate = update;

    const bool external = m_hasSong && !localControls;
    for (auto *button : {m_prevTrack, m_play, m_nextTrack}) {
        button->setEnabled(localControls);
        button->setVisible(!external);
    }
    m_play->setAccessibleName(playing ? tr("暂停") : tr("播放"));
    m_play->setToolTip(m_play->accessibleName());
    m_play->setIcon(PlayerIcons::icon(playing ? PlayerIcons::Pause : PlayerIcons::Play, Qt::white));
    m_playbackRate->setVisible(!external);
    m_playbackRate->setEnabled(localControls);
    const int speedIndex = m_playbackRate->findData(rate);
    if (speedIndex >= 0 && m_playbackRate->currentIndex() != speedIndex) m_playbackRate->setCurrentIndex(speedIndex);
    m_source->setVisible(external);
    m_sourceText->setVisible(external);
    m_source->setToolTip(tr("系统播放 · 在原播放器控制进度和倍速"));
    m_progress->setEnabled(canSeek);
    if (!m_progress->isSliderDown()) {
        const int maximum = int(qBound(qint64(0), duration, qint64(std::numeric_limits<int>::max())));
        m_progress->setMaximum(maximum);
        m_progress->setValue(int(qBound(qint64(0), position, qint64(maximum))));
        m_elapsed->setText(hasTimeline ? timeLabel(position) : QStringLiteral("--:--"));
    }
    m_duration->setText(duration > 0 ? timeLabel(duration) : QStringLiteral("--:--"));

    const QString lyric = line.value("text").toString();
    QString current = lyric;
    if (!m_hasSong) current = tr("等待播放");
    else if (!m_hasLyrics) current = tr("为这首歌选择歌词");
    else if (!hasTimeline) current = tr("等待播放进度");
    else if (lineIndex < 0) current = tr("等待歌词开始");
    const QString normalName = lyric.isEmpty() ? "focusPlaceholder" : "focusCurrent";
    if (m_current->objectName() != normalName) {
        m_current->setObjectName(normalName);
        m_current->style()->unpolish(m_current);
        m_current->style()->polish(m_current);
    }
    showText(m_previous, m_options.surrounding ? line.value("previous").toString() : QString());
    if (m_current->text() != current) m_current->setText(current);
    showText(m_translation, m_options.translation ? line.value("translation").toString() : QString());
    showText(m_next, m_options.surrounding ? line.value("next").toString() : QString());
}

void LyricsOnlyView::drawFrame(qint64 position, qint64 duration, const LrcLine *line, qint64 end)
{
    if (!m_progress->isSliderDown()) {
        if (duration > 0) m_progress->setValue(int(qMin<qint64>(position, m_progress->maximum())));
        const auto elapsed = timeLabel(position);
        if (elapsed != m_elapsed->text()) m_elapsed->setText(elapsed);
    }
    auto *label = static_cast<SingingLabel *>(m_current);
    if (!line || line->text.isEmpty()) return label->setFill(-1);
    const qint64 offset = position - line->startMs;
    double edge = end > line->startMs ? double(offset) * line->text.size() / (end - line->startMs) : 0;
    if (line->hasTiming && !line->chars.isEmpty()) {
        const auto &marks = line->chars;
        const auto next = std::upper_bound(marks.cbegin(), marks.cend(), offset,
            [](qint64 time, const CharTiming &mark) { return time < mark.offsetMs; });
        if (next == marks.cbegin()) edge = 0;
        else {
            const auto &mark = *(next - 1);
            const int target = next == marks.cend() ? int(line->text.size()) : next->charIndex;
            const auto until = next == marks.cend() ? mark.offsetMs + 300 : next->offsetMs;
            const double part = qMin(1.0, double(offset - mark.offsetMs) / (until - mark.offsetMs));
            edge = mark.charIndex + part * (target - mark.charIndex);
        }
    }
    label->setFill(qBound(0.0, edge, double(line->text.size())));
}
