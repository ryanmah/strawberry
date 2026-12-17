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

#ifndef RYTUNESUPDATER_H
#define RYTUNESUPDATER_H

#include <QObject>
#include <QString>
#include <QUrl>
#include <QPointer>
#include <QByteArray>

#include "includes/shared_ptr.h"

class QNetworkReply;
class QWidget;
class NetworkAccessManager;

namespace RyTunes {

// Checks the fork's GitHub Releases for a newer ryTunes build, and on Windows downloads the installer, checks its SHA-256 and runs it.
// Each installer build is published as a release tagged build-<number>; the running build's number is RYTUNES_BUILD (0 for local builds).
class Updater : public QObject {
  Q_OBJECT

 public:
  explicit Updater(SharedPtr<NetworkAccessManager> network, QObject *parent = nullptr);

  struct Release {
    int build = 0;
    QString name;
    QString notes;
    QUrl page_url;
    QUrl installer_url;
    QString installer_name;
    qint64 installer_size = 0;
    QUrl checksum_url;
  };

  static constexpr char kSettingsGroup[] = "ryTunes";
  static constexpr char kCheckAutomatically[] = "check_for_updates";
  static constexpr char kSkippedBuild[] = "skipped_update_build";
  static constexpr char kLastCheck[] = "last_update_check";

  static int CurrentBuild();
  static QString CurrentVersionText();
  // Whether this platform can install the update itself (Windows), otherwise the release page is opened.
  static bool CanInstall();

  void Check();
  void DownloadAndInstall(const Release &release);
  void Cancel();
  bool busy() const { return !reply_.isNull(); }

  // At startup: checks once a day when enabled, and asks about a newer build that wasn't skipped.
  static void CheckOnStartup(SharedPtr<NetworkAccessManager> network, QWidget *parent_window);
  // Asks whether to install the release (Install / Skip this build / Later), and does it.
  static void PromptForRelease(Updater *updater, const Release &release, QWidget *parent_window);

 Q_SIGNALS:
  void CheckFinished(const bool update_available, const RyTunes::Updater::Release &release);
  void CheckFailed(const QString &error);
  void DownloadProgress(const qint64 received, const qint64 total);
  void DownloadFailed(const QString &error);
  // The installer was started, ryTunes quits next.
  void InstallerStarted();

 private Q_SLOTS:
  void CheckReplyFinished();
  void ChecksumReplyFinished();
  void InstallerReplyFinished();

 private:
  QNetworkReply *Get(const QUrl &url);
  void DownloadInstaller();
  void RunInstaller();

 private:
  SharedPtr<NetworkAccessManager> network_;
  QPointer<QNetworkReply> reply_;
  Release release_;
  QString expected_sha256_;
  QString installer_path_;
};

}  // namespace RyTunes

#endif  // RYTUNESUPDATER_H
