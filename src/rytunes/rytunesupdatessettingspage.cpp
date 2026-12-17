/*
 * ryTunes, a fork of Strawberry Music Player
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <QLabel>
#include <QCheckBox>
#include <QPushButton>
#include <QProgressBar>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDateTime>
#include <QLocale>

#include "core/settings.h"
#include "core/iconloader.h"
#include "settings/settingsdialog.h"

#include "rytunesupdatessettingspage.h"
#include "rytunesartistinfo.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

UpdatesSettingsPage::UpdatesSettingsPage(SettingsDialog *dialog, SharedPtr<NetworkAccessManager> network, QWidget *parent)
    : SettingsPage(dialog, parent),
      contents_(new QWidget(this)),
      updater_(new Updater(network, this)) {

  // "ryTunes": the fork's own settings, updates and online artist info.
  setWindowTitle(u"ryTunes"_s);
  setWindowIcon(IconLoader::Load(u"view-refresh"_s, true, 0, 32));

  QVBoxLayout *page_layout = new QVBoxLayout(this);
  page_layout->setContentsMargins(0, 0, 0, 0);
  page_layout->addWidget(contents_);
  QVBoxLayout *layout = new QVBoxLayout(contents_);

  QGroupBox *version_group = new QGroupBox(tr("ryTunes"), contents_);
  QVBoxLayout *version_layout = new QVBoxLayout(version_group);
  version_ = new QLabel(Updater::CurrentVersionText(), version_group);
  version_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  version_layout->addWidget(version_);
  check_automatically_ = new QCheckBox(tr("Check for updates when ryTunes starts (once a day)"), version_group);
  check_automatically_->setObjectName(u"check_automatically"_s);
  version_layout->addWidget(check_automatically_);
  layout->addWidget(version_group);

  QGroupBox *update_group = new QGroupBox(tr("Update"), contents_);
  QVBoxLayout *update_layout = new QVBoxLayout(update_group);
  status_ = new QLabel(tr("Updates come from the releases of github.com/ryanmah/strawberry."), update_group);
  status_->setWordWrap(true);
  update_layout->addWidget(status_);
  notes_ = new QLabel(update_group);
  notes_->setWordWrap(true);
  notes_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  notes_->hide();
  update_layout->addWidget(notes_);
  progress_ = new QProgressBar(update_group);
  progress_->setRange(0, 100);
  progress_->hide();
  update_layout->addWidget(progress_);
  QHBoxLayout *buttons = new QHBoxLayout;
  check_button_ = new QPushButton(tr("Check now"), update_group);
  install_button_ = new QPushButton(Updater::CanInstall() ? tr("Download and install") : tr("Open download page"), update_group);
  install_button_->setProperty("primary", true);
  install_button_->setEnabled(false);
  buttons->addWidget(check_button_);
  buttons->addWidget(install_button_);
  buttons->addStretch();
  update_layout->addLayout(buttons);
  layout->addWidget(update_group);

  QGroupBox *artist_group = new QGroupBox(tr("Artist pages"), contents_);
  QVBoxLayout *artist_layout = new QVBoxLayout(artist_group);
  artist_info_online_ = new QCheckBox(tr("Show artist info from MusicBrainz, ListenBrainz and Wikipedia"), artist_group);
  artist_info_online_->setObjectName(u"artist_info_online"_s);
  artist_layout->addWidget(artist_info_online_);
  QLabel *artist_help = new QLabel(tr("Facts, a bio and photo, the popular songs and the whole discography. The artist's name is sent to these sites, and the answers are kept for two weeks."), artist_group);
  artist_help->setWordWrap(true);
  artist_help->setObjectName(u"rtHelpText"_s);
  artist_layout->addWidget(artist_help);
  layout->addWidget(artist_group);
  layout->addStretch();

  QObject::connect(check_button_, &QPushButton::clicked, this, &UpdatesSettingsPage::CheckNow);
  QObject::connect(install_button_, &QPushButton::clicked, this, &UpdatesSettingsPage::Install);
  QObject::connect(updater_, &Updater::CheckFinished, this, &UpdatesSettingsPage::CheckFinished);
  QObject::connect(updater_, &Updater::CheckFailed, this, &UpdatesSettingsPage::CheckFailed);
  QObject::connect(updater_, &Updater::DownloadProgress, this, &UpdatesSettingsPage::DownloadProgress);
  QObject::connect(updater_, &Updater::DownloadFailed, this, &UpdatesSettingsPage::DownloadFailed);
  QObject::connect(updater_, &Updater::InstallerStarted, this, [this]() { status_->setText(tr("The installer is starting, ryTunes will close.")); });

}

void UpdatesSettingsPage::Load() {

  Settings s;
  s.beginGroup(Updater::kSettingsGroup);
  check_automatically_->setChecked(s.value(Updater::kCheckAutomatically, true).toBool());
  artist_info_online_->setChecked(s.value(ArtistInfoFetcher::kEnabled, true).toBool());
  const qint64 last_check = s.value(Updater::kLastCheck, 0).toLongLong();
  s.endGroup();
  if (last_check > 0 && !updater_->busy() && release_.build == 0) {
    status_->setText(tr("Last checked %1.").arg(QLocale().toString(QDateTime::fromSecsSinceEpoch(last_check), QLocale::ShortFormat)));
  }
  Init(contents_);

}

void UpdatesSettingsPage::Save() {

  Settings s;
  s.beginGroup(Updater::kSettingsGroup);
  s.setValue(Updater::kCheckAutomatically, check_automatically_->isChecked());
  s.setValue(ArtistInfoFetcher::kEnabled, artist_info_online_->isChecked());
  s.endGroup();

}

void UpdatesSettingsPage::CheckNow() {
  status_->setText(tr("Checking for updates…"));
  notes_->hide();
  install_button_->setEnabled(false);
  check_button_->setEnabled(false);
  updater_->Check();
}

void UpdatesSettingsPage::CheckFinished(const bool update_available, const Updater::Release &release) {

  check_button_->setEnabled(true);
  release_ = release;
  if (update_available) {
    status_->setText(tr("ryTunes build %1 is available.").arg(release.build));
    QString notes = release.notes.trimmed();
    if (notes.length() > 800) notes = notes.left(800) + u"…"_s;
    notes_->setText(notes);
    notes_->setVisible(!notes.isEmpty());
    install_button_->setEnabled(true);
  }
  else {
    status_->setText(tr("ryTunes is up to date (build %1 is the newest).").arg(release.build));
  }

}

void UpdatesSettingsPage::CheckFailed(const QString &error) {
  check_button_->setEnabled(true);
  status_->setText(error);
}

void UpdatesSettingsPage::Install() {

  if (release_.build <= 0) return;
  if (Updater::CanInstall()) {
    status_->setText(tr("Downloading build %1…").arg(release_.build));
    progress_->setValue(0);
    progress_->show();
    install_button_->setEnabled(false);
    check_button_->setEnabled(false);
  }
  updater_->DownloadAndInstall(release_);

}

void UpdatesSettingsPage::DownloadProgress(const qint64 received, const qint64 total) {
  if (total > 0) progress_->setValue(static_cast<int>(received * 100 / total));
}

void UpdatesSettingsPage::DownloadFailed(const QString &error) {
  progress_->hide();
  status_->setText(error);
  install_button_->setEnabled(true);
  check_button_->setEnabled(true);
}

}  // namespace RyTunes
