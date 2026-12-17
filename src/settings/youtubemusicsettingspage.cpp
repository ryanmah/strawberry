/*
 * Strawberry Music Player
 * YouTube Music integration
 *
 * Strawberry is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Strawberry is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Strawberry.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QShowEvent>

#include "settingsdialog.h"
#include "youtubemusicsettingspage.h"
#include "ui_youtubemusicsettingspage.h"
#include "core/iconloader.h"
#include "core/settings.h"
#include "youtubemusic/youtubemusicytdlp.h"
#include "constants/youtubemusicsettings.h"

using namespace Qt::Literals::StringLiterals;
using namespace YouTubeMusicSettings;

namespace {
constexpr char kYtDlpUrl[] = "https://github.com/yt-dlp/yt-dlp#installation";
}

YouTubeMusicSettingsPage::YouTubeMusicSettingsPage(SettingsDialog *dialog, const SharedPtr<StreamingServices> streaming_services, QWidget *parent)
    : StreamingSettingsPage(dialog, streaming_services, Song::Source::YouTubeMusic, parent),
      ui_(new Ui::YouTubeMusicSettingsPage) {

  ui_->setupUi(this);
  setWindowIcon(IconLoader::Load(u"youtubemusic"_s, true, 0, 32));

  ui_->cookies_from_browser->addItem(tr("None"), QString());
  ui_->cookies_from_browser->addItem(u"Firefox"_s, u"firefox"_s);
  ui_->cookies_from_browser->addItem(u"Chrome"_s, u"chrome"_s);
  ui_->cookies_from_browser->addItem(u"Chromium"_s, u"chromium"_s);
  ui_->cookies_from_browser->addItem(u"Brave"_s, u"brave"_s);
  ui_->cookies_from_browser->addItem(u"Edge"_s, u"edge"_s);
  ui_->cookies_from_browser->addItem(u"Opera"_s, u"opera"_s);
  ui_->cookies_from_browser->addItem(u"Vivaldi"_s, u"vivaldi"_s);
#ifdef Q_OS_MACOS
  ui_->cookies_from_browser->addItem(u"Safari"_s, u"safari"_s);
#endif

  ui_->playback_mode->addItem(tr("Download to cache, then play (most reliable)"), static_cast<int>(PlaybackMode::Cache));
  ui_->playback_mode->addItem(tr("Stream directly (starts fastest)"), static_cast<int>(PlaybackMode::Direct));

  ui_->download_format->addItem(tr("Original M4A/AAC (no conversion)"), static_cast<int>(DownloadFormat::OriginalM4A));
  ui_->download_format->addItem(tr("Opus (needs ffmpeg)"), static_cast<int>(DownloadFormat::Opus));
  ui_->download_format->addItem(tr("MP3 (needs ffmpeg, re-encoded)"), static_cast<int>(DownloadFormat::MP3));

  QObject::connect(ui_->button_ytdlp_browse, &QPushButton::clicked, this, &YouTubeMusicSettingsPage::BrowseYtDlp);
  QObject::connect(ui_->button_download_directory_browse, &QPushButton::clicked, this, &YouTubeMusicSettingsPage::BrowseDownloadDirectory);
  QObject::connect(ui_->ytdlp_path, &QLineEdit::editingFinished, this, &YouTubeMusicSettingsPage::UpdateYtDlpStatus);

  InitStreamingService(QList<QWidget*>());

}

YouTubeMusicSettingsPage::~YouTubeMusicSettingsPage() { delete ui_; }

void YouTubeMusicSettingsPage::showEvent(QShowEvent *e) {

  UpdateYtDlpStatus();
  SettingsPage::showEvent(e);

}

void YouTubeMusicSettingsPage::UpdateYtDlpStatus() {

  const QString ytdlp = YouTubeMusicYtDlp::FindExecutable(ui_->ytdlp_path->text());
  const QString ffmpeg = YouTubeMusicYtDlp::FindFfmpeg();

  QStringList lines;
  if (ytdlp.isEmpty()) {
    lines << tr("yt-dlp was not found. <a href=\"%1\">Install yt-dlp</a>, then restart Strawberry or choose its location here.").arg(QLatin1String(kYtDlpUrl));
  }
  else {
    lines << tr("Using %1").arg(ytdlp.toHtmlEscaped());
  }
  const YouTubeMusicYtDlp::JsRuntime js_runtime = YouTubeMusicYtDlp::FindJsRuntime();
  if (js_runtime.isValid()) {
    lines << tr("JavaScript runtime: %1 (%2)").arg(js_runtime.name, js_runtime.path.toHtmlEscaped());
  }
  else {
    lines << u"<b>"_s + tr("No JavaScript runtime was found. YouTube needs one, without it downloads and playback fail with \"HTTP Error 403\". <a href=\"%1\">Install Deno</a>, then restart ryTunes.").arg(u"https://docs.deno.com/runtime/getting_started/installation/"_s) + u"</b>"_s;
  }
  if (ffmpeg.isEmpty()) {
    lines << tr("ffmpeg was not found, so only the original M4A format can be downloaded.");
  }
  ui_->label_ytdlp_status->setText(lines.join(u"<br>"_s));

}

void YouTubeMusicSettingsPage::BrowseYtDlp() {

  const QString filename = QFileDialog::getOpenFileName(this, tr("Choose yt-dlp"), ui_->ytdlp_path->text());
  if (filename.isEmpty()) return;
  ui_->ytdlp_path->setText(filename);
  UpdateYtDlpStatus();
  set_changed();

}

void YouTubeMusicSettingsPage::BrowseDownloadDirectory() {

  const QString directory = QFileDialog::getExistingDirectory(this, tr("Choose the download directory"), ui_->download_directory->text());
  if (directory.isEmpty()) return;
  ui_->download_directory->setText(directory);
  set_changed();

}

void YouTubeMusicSettingsPage::Load() {

  Settings s;
  s.beginGroup(kSettingsGroup);

  ui_->enable->setChecked(s.value(kEnabled, kDefaultEnabled).toBool());
  ui_->ytdlp_path->setText(s.value(kYtDlpPath).toString());
  ComboBoxLoadFromSettings(s, ui_->cookies_from_browser, QLatin1String(kCookiesFromBrowser), QString());
  ComboBoxLoadFromSettings(s, ui_->playback_mode, QLatin1String(kPlaybackMode), static_cast<int>(kDefaultPlaybackMode));

  ui_->searchdelay->setValue(s.value(kSearchDelay, kDefaultSearchDelay).toInt());
  ui_->artistssearchlimit->setValue(s.value(kArtistsSearchLimit, kDefaultArtistsSearchLimit).toInt());
  ui_->albumsperartist->setValue(s.value(kAlbumsPerArtist, kDefaultAlbumsPerArtist).toInt());
  ui_->albumssearchlimit->setValue(s.value(kAlbumsSearchLimit, kDefaultAlbumsSearchLimit).toInt());
  ui_->songssearchlimit->setValue(s.value(kSongsSearchLimit, kDefaultSongsSearchLimit).toInt());

  ui_->download_directory->setText(s.value(kDownloadDirectory).toString());
  ComboBoxLoadFromSettings(s, ui_->download_format, QLatin1String(kDownloadFormat), static_cast<int>(kDefaultDownloadFormat));
  ui_->download_concurrent->setValue(s.value(kDownloadConcurrent, kDefaultDownloadConcurrent).toInt());
  ui_->checkbox_download_save_cover->setChecked(s.value(kDownloadSaveCover, kDefaultDownloadSaveCover).toBool());
  ui_->checkbox_download_embed_cover->setChecked(s.value(kDownloadEmbedCover, kDefaultDownloadEmbedCover).toBool());

  s.endGroup();

  UpdateYtDlpStatus();

  Init(ui_->layout_youtubemusicsettingspage->parentWidget());

  if (!Settings().childGroups().contains(QLatin1String(kSettingsGroup))) set_changed();

}

void YouTubeMusicSettingsPage::Save() {

  Settings s;
  s.beginGroup(kSettingsGroup);

  s.setValue(kEnabled, ui_->enable->isChecked());
  s.setValue(kYtDlpPath, ui_->ytdlp_path->text());
  s.setValue(kCookiesFromBrowser, ui_->cookies_from_browser->currentData().toString());
  s.setValue(kPlaybackMode, ui_->playback_mode->currentData().toInt());

  s.setValue(kSearchDelay, ui_->searchdelay->value());
  s.setValue(kArtistsSearchLimit, ui_->artistssearchlimit->value());
  s.setValue(kAlbumsPerArtist, ui_->albumsperartist->value());
  s.setValue(kAlbumsSearchLimit, ui_->albumssearchlimit->value());
  s.setValue(kSongsSearchLimit, ui_->songssearchlimit->value());

  s.setValue(kDownloadDirectory, ui_->download_directory->text());
  s.setValue(kDownloadFormat, ui_->download_format->currentData().toInt());
  s.setValue(kDownloadConcurrent, ui_->download_concurrent->value());
  s.setValue(kDownloadSaveCover, ui_->checkbox_download_save_cover->isChecked());
  s.setValue(kDownloadEmbedCover, ui_->checkbox_download_embed_cover->isChecked());

  s.endGroup();

}
