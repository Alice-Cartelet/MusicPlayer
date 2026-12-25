#include "songfeaturessettings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QFormLayout *card(QVBoxLayout *page, const QString &name)
{
    auto *box = new QGroupBox(name);
    box->setObjectName("settingsGroup");
    auto *form = new QFormLayout(box);
    form->setContentsMargins(18, 16, 18, 18);
    form->setSpacing(12);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    page->addWidget(box);
    return form;
}

QLabel *statusLabel()
{
    auto *label = new QLabel;
    label->setObjectName("featureStatus");
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QHBoxLayout *buttons(std::initializer_list<QPushButton *> items)
{
    auto *row = new QHBoxLayout;
    row->setSpacing(7);
    for (auto *button : items) row->addWidget(button);
    row->addStretch();
    return row;
}
}

SongFeaturesSettings::SongFeaturesSettings(SongLibrary *library, SongAi *ai, QDialog *dialog,
                                           QVBoxLayout *systemPage, QVBoxLayout *htmlPage, QVBoxLayout *aiPage,
                                           QVBoxLayout *generationPage)
    : QObject(dialog), m_library(library), m_ai(ai), m_dialog(dialog)
{
    auto *system = card(systemPage, tr("播放来源"));
    m_systemEnabled = new QCheckBox(tr("检测 Windows 系统播放"));
    m_systemStatus = statusLabel();
    system->addRow(m_systemEnabled);
    system->addRow(m_systemStatus);
    auto *lyrics = card(systemPage, tr("当前歌曲与歌词"));
    m_songStatus = statusLabel();
    m_lyricStatus = statusLabel();
    m_chooseLyric = new QPushButton(tr("选择本地歌词"));
    m_rematch = new QPushButton(tr("重新匹配"));
    lyrics->addRow(m_songStatus);
    lyrics->addRow(m_lyricStatus);
    lyrics->addRow(buttons({m_chooseLyric, m_rematch}));
    connect(m_chooseLyric, &QPushButton::clicked, this, [this] {
        chooseLyricFile(m_current, m_lyrics, m_dialog);
    });
    connect(m_rematch, &QPushButton::clicked, this, &SongFeaturesSettings::rematchRequested);

    auto *walls = card(htmlPage, tr("逐曲壁纸"));
    m_wallpaperStatus = statusLabel();
    m_bindWallpaper = new QPushButton(tr("为当前歌曲绑定 HTML"));
    m_removeWallpaper = new QPushButton(tr("移除选中的绑定"));
    m_wallpapers = new QListWidget;
    m_wallpapers->setObjectName("featureList");
    m_wallpapers->setMinimumHeight(105);
    m_wallpapers->setSelectionMode(QAbstractItemView::ExtendedSelection);
    walls->addRow(m_wallpaperStatus);
    walls->addRow(m_wallpapers);
    walls->addRow(buttons({m_bindWallpaper, m_removeWallpaper}));
    connect(m_wallpapers, &QListWidget::itemSelectionChanged, this, [this] {
        m_removeWallpaper->setEnabled(!m_wallpapers->selectedItems().isEmpty());
    });
    connect(m_library, &SongLibrary::wallpapersChanged, this, &SongFeaturesSettings::refreshWallpapers);
    connect(m_bindWallpaper, &QPushButton::clicked, this, [this] {
        const SongTrack song = m_current;
        const QString lyric = m_lyrics;
        const QString path = QFileDialog::getOpenFileName(m_dialog, tr("选择 %1 的壁纸").arg(song.title),
            m_library->wallpaper(song, lyric), tr("HTML 文件 (*.html *.htm)"));
        if (!path.isEmpty() && !m_library->setWallpaper(song, lyric, path))
            showError(tr("无法保存歌曲壁纸绑定。"));
    });
    connect(m_removeWallpaper, &QPushButton::clicked, this, [this] {
        QStringList keys;
        for (const auto *item : m_wallpapers->selectedItems()) keys.append(item->data(Qt::UserRole).toString());
        if (!keys.isEmpty() && !m_library->removeWallpapers(keys)) showError(tr("无法移除歌曲壁纸绑定。"));
    });

    auto *api = card(aiPage, tr("API 连接"));
    m_provider = new QComboBox;
    m_provider->setObjectName("featureCombo");
    m_provider->addItem(tr("DeepSeek"), "deepseek");
    m_provider->addItem(tr("OpenAI GPT"), "openai");
    m_model = new QLineEdit;
    m_model->setMaxLength(120);
    m_key = new QLineEdit;
    m_key->setEchoMode(QLineEdit::Password);
    m_key->setMaxLength(2048);
    m_key->setPlaceholderText(tr("在 Windows 凭据管理器中保存"));
    m_showKey = new QPushButton(tr("显示"));
    m_showKey->setCheckable(true);
    auto *keyRow = new QHBoxLayout;
    keyRow->addWidget(m_key, 1);
    keyRow->addWidget(m_showKey);
    auto *test = new QPushButton(tr("测试连接"));
    test->setObjectName("dlgBtnPrimary");
    m_apiStatus = statusLabel();
    m_apiStatus->hide();
    m_autoMatch = new QCheckBox(tr("本地匹配不确定时，将歌曲信息和完整歌词文件名目录发给 AI"));
    auto *usage = statusLabel();
    usage->setText(m_ai->lastLyricUsage());
    usage->setVisible(!usage->text().isEmpty());
    api->addRow(tr("供应商"), m_provider);
    api->addRow(tr("模型"), m_model);
    api->addRow(tr("API Key"), keyRow);
    api->addRow(buttons({test}));
    api->addRow(m_apiStatus);
    auto *matching = card(aiPage, tr("歌词匹配"));
    matching->addRow(m_autoMatch);
    matching->addRow(usage);
    connect(m_ai, &SongAi::lyricUsageChanged, usage, [usage](const QString &value) {
        usage->setText(value);
        usage->show();
    });
    connect(m_showKey, &QPushButton::toggled, this, [this](bool shown) {
        m_key->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
        m_showKey->setText(shown ? tr("隐藏") : tr("显示"));
    });
    connect(m_provider, &QComboBox::currentIndexChanged, this, &SongFeaturesSettings::changeProvider);
    connect(test, &QPushButton::clicked, this, [this, test] {
        const auto config = options();
        test->setEnabled(false);
        m_apiStatus->setText(tr("正在测试 %1…").arg(config.model));
        m_apiStatus->show();
        m_ai->test(config, this, [this, test, config](const QString &error) {
            test->setEnabled(true);
            const auto current = options();
            if (current.provider == config.provider && current.model == config.model && current.apiKey == config.apiKey)
                m_apiStatus->setText(error.isEmpty() ? tr("连接成功。") : error);
        });
    });

    auto *generator = card(generationPage, tr("HTML 生成测试"));
    m_style = new QComboBox;
    m_style->setObjectName("featureCombo");
    m_style->setEditable(true);
    m_style->addItems({tr("按歌曲氛围"), tr("极简"), tr("复古像素"), tr("霓虹")});
    m_useMeme = new QCheckBox(tr("应用热梗，由 AI 自动创作"));
    m_generateOne = new QPushButton(tr("生成当前歌曲"));
    m_generateBatch = new QPushButton(tr("选择歌曲批量生成"));
    m_cancelGeneration = new QPushButton(tr("停止生成"));
    m_results = new QListWidget;
    m_results->setObjectName("featureList");
    m_results->setMinimumHeight(110);
    m_results->setMaximumHeight(140);
    m_results->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_generationStatus = statusLabel();
    m_generationStatus->setText(tr("生成完成后，选择结果进行预览或绑定。"));
    m_preview = new QPushButton(tr("预览"));
    m_apply = new QPushButton(tr("绑定选中的结果"));
    generator->addRow(tr("主题风格"), m_style);
    generator->addRow(m_useMeme);
    generator->addRow(buttons({m_generateOne, m_generateBatch, m_cancelGeneration}));
    generator->addRow(m_generationStatus);
    generator->addRow(m_results);
    generator->addRow(buttons({m_preview, m_apply}));
    connect(m_generateOne, &QPushButton::clicked, this, [this] { generate({m_current}); });
    connect(m_generateBatch, &QPushButton::clicked, this, &SongFeaturesSettings::pickBatch);
    connect(m_cancelGeneration, &QPushButton::clicked, this, [this] {
        ++m_generationId;
        m_generating = false;
        m_generationOptions = {};
        m_generationStatus->setText(tr("已停止。已完成的结果仍可预览和绑定。"));
        updateGenerationControls();
    });
    connect(m_results, &QListWidget::itemSelectionChanged, this, &SongFeaturesSettings::updateGenerationControls);
    connect(m_preview, &QPushButton::clicked, this, [this] {
        const auto chosen = m_results->selectedItems();
        if (chosen.size() != 1) return;
        const QString file = chosen.constFirst()->data(Qt::UserRole).toString();
        if (!SongLibrary::usableFile(file, {"html"}) || !QDesktopServices::openUrl(QUrl::fromLocalFile(file)))
            showError(tr("无法打开本地 HTML 预览。"));
    });
    connect(m_apply, &QPushButton::clicked, this, &SongFeaturesSettings::applySelected);
    refreshWallpapers();
    updateGenerationControls();
}

void SongFeaturesSettings::load()
{
    const QSettings settings("MusicPlayer", "MusicPlayer");
    const QSignalBlocker blocker(m_provider);
    m_drafts.clear();
    m_loadedProvider = settings.value("songAi/provider", "deepseek").toString();
    m_provider->setCurrentIndex(qMax(0, m_provider->findData(m_loadedProvider)));
    m_loadedProvider.clear();
    changeProvider();
    m_showKey->setChecked(false);
    m_systemEnabled->setChecked(settings.value("systemMediaEnabled", true).toBool());
    m_autoMatch->setChecked(SongAi::automaticMatching());
    m_useMeme->setChecked(settings.value("songAi/useMeme", false).toBool());
}

bool SongFeaturesSettings::save()
{
    const auto current = options();
    m_drafts.insert(current.provider, current);
    QHash<QString, QString> savedKeys;
    for (const auto &draft : std::as_const(m_drafts)) {
        const QString previous = SongAi::storedKey(draft.provider);
        if (previous == draft.apiKey) continue;
        if (!SongAi::saveKey(draft.provider, draft.apiKey)) {
            for (auto it = savedKeys.cbegin(); it != savedKeys.cend(); ++it) SongAi::saveKey(it.key(), it.value());
            m_apiStatus->setText(tr("无法将 API Key 保存到 Windows 凭据管理器。"));
            m_apiStatus->show();
            showError(m_apiStatus->text());
            return false;
        }
        savedKeys.insert(draft.provider, previous);
    }
    QSettings settings("MusicPlayer", "MusicPlayer");
    for (const auto &draft : std::as_const(m_drafts)) settings.setValue("songAi/model/" + draft.provider, draft.model);
    settings.setValue("songAi/provider", current.provider);
    settings.setValue("songAi/autoMatch", m_autoMatch->isChecked());
    settings.setValue("songAi/useMeme", m_useMeme->isChecked());
    settings.setValue("systemMediaEnabled", m_systemEnabled->isChecked());
    return true;
}

void SongFeaturesSettings::changeProvider()
{
    if (!m_loadedProvider.isEmpty()) {
        m_drafts.insert(m_loadedProvider, {m_loadedProvider, m_model->text().trimmed(), m_key->text().trimmed()});
    }
    m_loadedProvider = m_provider->currentData().toString();
    const QSettings settings("MusicPlayer", "MusicPlayer");
    const auto draft = m_drafts.contains(m_loadedProvider) ? m_drafts.value(m_loadedProvider) : SongAi::Options{
        m_loadedProvider, settings.value("songAi/model/" + m_loadedProvider, SongAi::defaultModel(m_loadedProvider)).toString(),
        SongAi::storedKey(m_loadedProvider)
    };
    m_model->setText(draft.model);
    m_key->setText(draft.apiKey);
    m_showKey->setChecked(false);
    m_apiStatus->clear();
    m_apiStatus->hide();
}

SongAi::Options SongFeaturesSettings::options() const
{
    const QString provider = m_provider->currentData().toString();
    const QString model = m_model->text().trimmed();
    return {provider, model.isEmpty() ? SongAi::defaultModel(provider) : model, m_key->text().trimmed()};
}

void SongFeaturesSettings::setCurrent(const SongTrack &song, const QString &lyrics, const QString &matchStatus,
                                     const QString &systemStatus)
{
    m_current = song;
    m_lyrics = lyrics;
    m_songStatus->setText(song.isValid() ? song.label() : tr("暂无歌曲"));
    m_lyricStatus->setText(lyrics.isEmpty() ? matchStatus : tr("%1 · %2").arg(matchStatus, QFileInfo(lyrics).fileName()));
    m_lyricStatus->setVisible(!m_lyricStatus->text().isEmpty());
    m_lyricStatus->setToolTip(lyrics);
    m_systemStatus->setText(systemStatus);
    m_chooseLyric->setEnabled(song.isValid());
    m_rematch->setEnabled(song.isValid());
    const QString wallpaper = m_library->wallpaper(song, lyrics);
    m_wallpaperStatus->setText(!song.isValid() ? tr("播放歌曲后可以绑定 HTML。") :
        wallpaper.isEmpty() ? tr("%1 · 使用默认壁纸").arg(song.label()) :
        tr("%1 · %2").arg(song.label(), QFileInfo(wallpaper).fileName()));
    m_wallpaperStatus->setToolTip(wallpaper);
    m_bindWallpaper->setEnabled(song.isValid());
    updateGenerationControls();
}

void SongFeaturesSettings::refreshWallpapers()
{
    m_wallpapers->clear();
    const auto walls = m_library->wallpapers();
    for (auto it = walls.begin(); it != walls.end(); ++it) {
        const auto wall = it.value().toObject();
        const QString path = wall.value("path").toString();
        const QString label = tr("%1  ·  %2").arg(wall.value("label").toString(), QFileInfo(path).fileName());
        auto *item = new QListWidgetItem(SongLibrary::usableFile(path, {"html", "htm"}) ? label : tr("%1（文件缺失）").arg(label),
                                         m_wallpapers);
        item->setData(Qt::UserRole, it.key());
        item->setToolTip(path);
    }
    m_wallpapers->sortItems();
    m_removeWallpaper->setEnabled(false);
}

void SongFeaturesSettings::pickBatch()
{
    QDialog picker(m_dialog);
    picker.setWindowTitle(tr("选择要生成 HTML 的歌曲"));
    picker.resize(460, 410);
    auto *layout = new QVBoxLayout(&picker);
    auto *label = new QLabel(tr("每首选中的歌曲会发起一次 API 请求。"));
    auto *tracks = new QListWidget;
    QList<SongTrack> batch = m_playlist;
    if (m_current.isValid() && m_current.filePath.isEmpty()) batch.prepend(m_current);
    for (const auto &song : std::as_const(batch)) {
        auto *item = new QListWidgetItem(song.label(), tracks);
        item->setCheckState(Qt::Unchecked);
        item->setToolTip(song.filePath);
    }
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    actions->button(QDialogButtonBox::Ok)->setText(tr("开始生成"));
    actions->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    actions->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(tracks, &QListWidget::itemChanged, &picker, [tracks, actions] {
        bool selected = false;
        for (int i = 0; i < tracks->count() && !selected; ++i) selected = tracks->item(i)->checkState() == Qt::Checked;
        actions->button(QDialogButtonBox::Ok)->setEnabled(selected);
    });
    connect(actions, &QDialogButtonBox::accepted, &picker, &QDialog::accept);
    connect(actions, &QDialogButtonBox::rejected, &picker, &QDialog::reject);
    layout->addWidget(label);
    layout->addWidget(tracks, 1);
    layout->addWidget(actions);
    if (picker.exec() != QDialog::Accepted) return;
    QList<SongTrack> selected;
    for (int i = 0; i < tracks->count(); ++i) {
        if (tracks->item(i)->checkState() == Qt::Checked) selected.append(batch.at(i));
    }
    generate(selected);
}

void SongFeaturesSettings::generate(const QList<SongTrack> &songs)
{
    if (songs.isEmpty() || m_generating) return;
    const auto config = options();
    if (config.apiKey.isEmpty()) {
        m_generationStatus->setText(tr("请先填写 API Key。"));
        return;
    }
    m_generationOptions = config;
    m_generationStyle = m_style->currentText().trimmed();
    m_generationUsesMeme = m_useMeme->isChecked();
    m_queue = songs;
    m_generationIndex = 0;
    ++m_generationId;
    m_generating = true;
    m_resultSongs.clear();
    m_results->clear();
    updateGenerationControls();
    generateNext();
}

void SongFeaturesSettings::generateNext()
{
    if (!m_generating) return;
    if (m_generationIndex >= m_queue.size()) {
        m_generating = false;
        m_generationOptions = {};
        m_generationStatus->setText(tr("已完成 %1 首，成功 %2 首。").arg(m_queue.size()).arg(m_resultSongs.size()));
        updateGenerationControls();
        return;
    }
    const auto song = m_queue.at(m_generationIndex);
    const auto request = m_generationId;
    m_generationStatus->setText(tr("%1 / %2 · 正在生成 %3").arg(m_generationIndex + 1).arg(m_queue.size()).arg(song.title));
    m_ai->generate(m_generationOptions, song, m_generationStyle, m_generationUsesMeme, this,
        [this, song, request](const QString &path, const QString &error) {
            if (request != m_generationId) {
                if (!path.isEmpty()) QFile::remove(path);
                return;
            }
            auto *item = new QListWidgetItem(error.isEmpty() ? song.label() : tr("%1 · %2").arg(song.label(), error), m_results);
            if (error.isEmpty()) {
                item->setData(Qt::UserRole, path);
                item->setData(Qt::UserRole + 1, m_resultSongs.size());
                item->setToolTip(path);
                m_resultSongs.append(song);
                if (m_resultSongs.size() == 1) m_results->setCurrentItem(item);
            } else {
                item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
            }
            ++m_generationIndex;
            QTimer::singleShot(0, this, [this, request] {
                if (request == m_generationId) generateNext();
            });
        });
}

void SongFeaturesSettings::updateGenerationControls()
{
    m_generateOne->setEnabled(!m_generating && m_current.isValid());
    m_generateBatch->setEnabled(!m_generating && (!m_playlist.isEmpty() || (m_current.isValid() && m_current.filePath.isEmpty())));
    m_cancelGeneration->setVisible(m_generating);
    const auto chosen = m_results->selectedItems();
    m_preview->setEnabled(chosen.size() == 1 && !chosen.constFirst()->data(Qt::UserRole).toString().isEmpty());
    m_apply->setEnabled(!chosen.isEmpty());
}

void SongFeaturesSettings::applySelected()
{
    int applied = 0;
    int failed = 0;
    for (const auto *item : m_results->selectedItems()) {
        const auto song = m_resultSongs.value(item->data(Qt::UserRole + 1).toInt());
        const QString path = item->data(Qt::UserRole).toString();
        if (m_library->setWallpaper(song, m_library->match(song).path, path)) ++applied;
        else ++failed;
    }
    m_generationStatus->setText(failed ? tr("已绑定 %1 首，%2 首保存失败。").arg(applied).arg(failed) :
                                       tr("已绑定 %1 首。").arg(applied));
}

void SongFeaturesSettings::showError(const QString &message)
{
    QMessageBox::warning(m_dialog, tr("歌曲关联"), message);
}

void SongFeaturesSettings::setPlaylist(const QList<SongTrack> &songs)
{
    m_playlist = songs;
    updateGenerationControls();
}

void SongFeaturesSettings::chooseLyricFile(SongTrack song, const QString &currentLyrics, QWidget *parent)
{
    if (!song.isValid()) return;
    const QSettings settings("MusicPlayer", "MusicPlayer");
    const QString initial = currentLyrics.isEmpty() ? settings.value("lyricsDir").toString() : currentLyrics;
    const QString file = QFileDialog::getOpenFileName(parent, tr("选择 %1 的歌词").arg(song.title),
        initial, tr("歌词 (*.lrc *.lrcx)"));
    if (file.isEmpty()) return;
    LrcxParser parser;
    if (!parser.load(file) || parser.isEmpty()) {
        QMessageBox::warning(parent, tr("歌词文件"), tr("文件里没有可用的时间轴，请选择包含时间戳的 LRC 或 LRCX 文件。"));
        return;
    }
    if (!m_library->setLyricMatch(song, file))
        QMessageBox::warning(parent, tr("歌词文件"), tr("无法保存这首歌的歌词绑定。"));
}
