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

#ifndef RYTUNESUPDATESSETTINGSPAGE_H
#define RYTUNESUPDATESSETTINGSPAGE_H

#include "settings/settingspage.h"
#include "rytunesupdater.h"

class QLabel;
class QCheckBox;
class QPushButton;
class QProgressBar;
class SettingsDialog;

namespace RyTunes {

// Settings → Updates: the running version, checking automatically, and Check now / Download and install.
class UpdatesSettingsPage : public SettingsPage {
  Q_OBJECT

 public:
  explicit UpdatesSettingsPage(SettingsDialog *dialog, SharedPtr<NetworkAccessManager> network, QWidget *parent = nullptr);

  void Load() override;
  void Save() override;

 private Q_SLOTS:
  void CheckNow();
  void CheckFinished(const bool update_available, const RyTunes::Updater::Release &release);
  void CheckFailed(const QString &error);
  void Install();
  void DownloadProgress(const qint64 received, const qint64 total);
  void DownloadFailed(const QString &error);

 private:
  QWidget *contents_;
  Updater *updater_;
  Updater::Release release_;
  QCheckBox *check_automatically_;
  QCheckBox *artist_info_online_;
  QLabel *version_;
  QLabel *status_;
  QLabel *notes_;
  QPushButton *check_button_;
  QPushButton *install_button_;
  QProgressBar *progress_;
};

}  // namespace RyTunes

#endif  // RYTUNESUPDATESSETTINGSPAGE_H
