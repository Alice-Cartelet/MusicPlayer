#pragma once
#include <QDialog>
#include <QPixmap>
class QBoxLayout;
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QSlider>
#include <QLabel>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QFile>
#include <QPoint>
#include <QComboBox>
#include "desktopwallpaper.h"
class SongFeaturesSettings;
class SongLibrary;
class SongAi;
class QListWidget;
class QListWidgetItem;
class QSpinBox;
class SettingsDialog : public QDialog
{
    Q_OBJECT
public: explicit SettingsDialog(SongLibrary *library, SongAi *ai, QWidget *parent=nullptr);
    SongFeaturesSettings *songFeatures() const { return m_songFeatures; }
    void reject() override;
    void selectLyricsOnlyPage();
    void setBackdrop(const QPixmap &art);
    QString musicDir() const;
    QString lyricsDir() const;
    bool showLyrics() const;
    float volume() const;
    bool minimizeToTray() const;
    bool hideOnHover() const;
    QString lyricColorSung() const;
    QString lyricColorUnsang() const;
    int lyricFontSize() const;
    QString lyricFontFamily() const;
    bool wallpaperLyricsEnabled() const;
    LyricOrientation wallpaperOrientation() const;
    QPoint wallpaperPosition() const;
    QString wallpaperColorCurrent() const;
    int wallpaperFontSize() const;
    int wallpaperTitleFontSize() const;
    int wallpaperExtraFontSize() const;
    WallpaperExtraLyricsMode wallpaperExtraLyricsMode() const;
    int wallpaperMaxHeightPercent() const;
    void setWallpaperMaxHeightPercent(int pct);
    void setMusicDir(const QString &d);
    void setLyricsDir(const QString &d);
    void setShowLyrics(bool v);
    void setVolume(float v);
    void setMinimizeToTray(bool v);
    void setHideOnHover(bool v);
    void setLyricColorSung(const QString &hex);
    void setLyricColorUnsang(const QString &hex);
    void setLyricFontSize(int v);
    void setLyricFontFamily(const QString &family);
    void setWallpaperLyricsEnabled(bool v);
    void setWallpaperOrientation( LyricOrientation o);
    void setWallpaperPosition( QPoint p);
    void setWallpaperColorCurrent( const QString &hex);
    void setWallpaperFontSize(int v);
    void setWallpaperTitleFontSize(int v);
    void setWallpaperExtraFontSize(int v);
    void setWallpaperExtraLyricsMode(WallpaperExtraLyricsMode mode);
    void loadSavedFonts();
    void setHtmlWallpaperSettings(const QString &path, bool enabled);
signals: void musicDirChanged( const QString &dir);
    void htmlWallpaperChanged(const QString &path, bool enabled);
    void lyricsDirChanged( const QString &dir);
    void showLyricsChanged( bool v);
    void volumeChanged( float v);
    void minimizeToTrayChanged( bool v);
    void hideOnHoverChanged( bool v);
    void lyricColorsChanged( const QString &sung, const QString &unsang);
    void miniOpacityChanged( int);
    void miniControlChanged( bool);
    void lyricFontSizeChanged( int);
    void lyricFontFamilyChanged( const QString &family);
    void wallpaperOpacityChanged( int);
    void wallpaperLyricsEnabledChanged( bool on);
    void wallpaperOrientationChanged( LyricOrientation o);
    void wallpaperPositionChanged( QPoint p);
    void wallpaperColorCurrentChanged( const QString &hex);
    void wallpaperFontSizeChanged(int px);
    void wallpaperTitleFontSizeChanged(int px);
    void wallpaperExtraFontSizeChanged(int px);
    void wallpaperExtraLyricsModeChanged(WallpaperExtraLyricsMode mode);
    void wallpaperMaxHeightPercentChanged(int pct);
private:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *event) override;
    void applyStyle();
    QPixmap m_backdrop;
    QWidget *m_rail = nullptr;
    QComboBox *m_compactMenu = nullptr;
    QList<QBoxLayout *> m_sections;
    int m_layoutMode = -1;
    void loadSettings();
    SongFeaturesSettings *m_songFeatures = nullptr;
    QListWidget *m_navigation = nullptr;
    QListWidgetItem *m_lyricsOnlyPage = nullptr;
    QSpinBox *m_focusFontSize = nullptr;
    QComboBox *m_focusTheme = nullptr;
    QCheckBox *m_focusSurrounding = nullptr;
    QCheckBox *m_focusTranslation = nullptr;
    QCheckBox *m_focusAi = nullptr;
    QCheckBox *m_chkHtmlWallpaper = nullptr;
    QLineEdit *m_edtHtmlWallpaper = nullptr;
    void updateSwatch( QLabel *swatch, const QString &hex);
    QLineEdit *m_edtMusic=nullptr;
    QLineEdit *m_edtLyrics=nullptr;
    QPushButton *m_btnMusic=nullptr;
    QPushButton *m_btnLyrics=nullptr;
    QPushButton *m_btnOk=nullptr;
    QPushButton *m_btnCancel=nullptr;
    QCheckBox *m_chkLyrics=nullptr;
    QCheckBox *m_chkTray=nullptr;
    QCheckBox *m_chkMiniControl=nullptr;
    QCheckBox *m_chkHideHover=nullptr;
    QSlider *m_volSlider=nullptr;
    QSlider *m_miniOpacitySlider=nullptr;
    QSlider *m_lyricFontSlider=nullptr;
    QSlider *m_wallOpacitySlider=nullptr;
    QLineEdit *m_edtColorSung=nullptr;
    QLineEdit *m_edtColorUnsang=nullptr;
    QLabel *m_swatchSung=nullptr;
    QLabel *m_swatchUnsang=nullptr;
    QFontComboBox *m_fontCombo=nullptr;
    QPushButton *m_btnImportFont=nullptr;
    QFontComboBox *m_wallFontCombo=nullptr;
    QCheckBox *m_chkWallpaper=nullptr;
    QComboBox *m_cmbOrientation=nullptr;
    QPushButton *m_btnPickPosition=nullptr;
    QLabel      *m_lblWallPos=nullptr;
    QPoint m_wallPos=
        {
            800,500
        }
    ;
    QLineEdit *m_edtWallColorCurr=nullptr;
    QLabel *m_swatchWallCurr=nullptr;
    QSlider *m_wallFontSlider=nullptr;
    QSlider *m_wallTitleFontSlider=nullptr;
    QSlider *m_wallExtraFontSlider=nullptr;
    QComboBox *m_cmbWallExtraMode=nullptr;
    QSlider *m_wallMaxHeightSlider=nullptr;
    QLabel  *m_lblWallMaxHeight=nullptr;
}
;
