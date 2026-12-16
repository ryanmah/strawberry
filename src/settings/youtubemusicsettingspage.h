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

#ifndef YOUTUBEMUSICSETTINGSPAGE_H
#define YOUTUBEMUSICSETTINGSPAGE_H

#include "config.h"

#include <QObject>
#include <QString>

#include "includes/shared_ptr.h"
#include "settings/streamingsettingspage.h"

class QShowEvent;
class StreamingServices;
class SettingsDialog;
class Ui_YouTubeMusicSettingsPage;

class YouTubeMusicSettingsPage : public StreamingSettingsPage {
  Q_OBJECT

 public:
  explicit YouTubeMusicSettingsPage(SettingsDialog *dialog, const SharedPtr<StreamingServices> streaming_services, QWidget *parent = nullptr);
  ~YouTubeMusicSettingsPage() override;

  void Load() override;
  void Save() override;

 protected:
  void showEvent(QShowEvent *e) override;

 private Q_SLOTS:
  void BrowseYtDlp();
  void BrowseDownloadDirectory();
  void UpdateYtDlpStatus();

 private:
  Ui_YouTubeMusicSettingsPage *ui_;
};

#endif  // YOUTUBEMUSICSETTINGSPAGE_H
