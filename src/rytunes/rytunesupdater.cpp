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

#include <QApplication>
#include <QWidget>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QDesktopServices>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QProgressDialog>

#include "version.h"
#include "core/logging.h"
#include "core/settings.h"
#include "core/networkaccessmanager.h"

#include "rytunesupdater.h"
#include "rytunesbranding.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr char kLatestReleaseUrl[] = "https://api.github.com/repos/ryanmah/strawberry/releases/latest";
constexpr qint64 kCheckIntervalSecs = 60LL * 60 * 24;
constexpr int kStartupDelayMs = 15000;

int BuildFromTag(const QString &tag) {
  // build-123
  const QRegularExpressionMatch match = QRegularExpression(u"^build-(\\d+)$"_s).match(tag);
  return match.hasMatch() ? match.captured(1).toInt() : 0;
}

}  // namespace

Updater::Updater(SharedPtr<NetworkAccessManager> network, QObject *parent) : QObject(parent), network_(network) {}

int Updater::CurrentBuild() { return RYTUNES_BUILD; }

QString Updater::CurrentVersionText() {
  // The upstream name is an argument, the branding translator would otherwise turn it into ryTunes.
  if (CurrentBuild() > 0) return tr("Build %1 (based on %2 %3)").arg(CurrentBuild()).arg(u"Strawberry"_s, QLatin1String(STRAWBERRY_VERSION_DISPLAY));
  return tr("Development build (based on %1 %2)").arg(u"Strawberry"_s, QLatin1String(STRAWBERRY_VERSION_DISPLAY));
}

bool Updater::CanInstall() {
#ifdef Q_OS_WIN
  return true;
#else
  return false;
#endif
}

QNetworkReply *Updater::Get(const QUrl &url) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, u"ryTunes/%1"_s.arg(CurrentBuild()));
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  return network_->get(request);
}

void Updater::Cancel() {
  if (reply_) {
    QObject::disconnect(reply_, nullptr, this, nullptr);
    reply_->abort();
    reply_->deleteLater();
  }
  reply_ = nullptr;
}

void Updater::Check() {

  Cancel();
  reply_ = Get(QUrl(QLatin1String(kLatestReleaseUrl)));
  QObject::connect(reply_, &QNetworkReply::finished, this, &Updater::CheckReplyFinished);

}

void Updater::CheckReplyFinished() {

  QNetworkReply *reply = reply_;
  reply_ = nullptr;
  if (!reply) return;
  reply->deleteLater();

  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (status == 404) {
    Q_EMIT CheckFailed(tr("No ryTunes releases have been published yet."));
    return;
  }
  if (reply->error() != QNetworkReply::NoError) {
    Q_EMIT CheckFailed(tr("Couldn't check for updates: %1").arg(reply->errorString()));
    return;
  }

  const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
  Release release;
  release.build = BuildFromTag(json["tag_name"_L1].toString());
  release.name = json["name"_L1].toString();
  release.notes = json["body"_L1].toString();
  release.page_url = QUrl(json["html_url"_L1].toString());
  const QJsonArray assets = json["assets"_L1].toArray();
  for (const QJsonValue &value : assets) {
    const QJsonObject asset = value.toObject();
    const QString name = asset["name"_L1].toString();
    if (name.startsWith("ryTunesSetup"_L1) && name.endsWith(".exe"_L1)) {
      release.installer_name = name;
      release.installer_url = QUrl(asset["browser_download_url"_L1].toString());
      release.installer_size = asset["size"_L1].toInteger();
    }
    else if (name.startsWith("ryTunesSetup"_L1) && name.endsWith(".exe.sha256sum"_L1)) {
      release.checksum_url = QUrl(asset["browser_download_url"_L1].toString());
    }
  }
  if (release.build <= 0) {
    Q_EMIT CheckFailed(tr("The newest release doesn't have a ryTunes build number."));
    return;
  }

  Settings s;
  s.beginGroup(kSettingsGroup);
  s.setValue(kLastCheck, QDateTime::currentSecsSinceEpoch());
  s.endGroup();

  // A local build (0) treats every published build as newer.
  release_ = release;
  Q_EMIT CheckFinished(release.build > CurrentBuild(), release);

}

void Updater::DownloadAndInstall(const Release &release) {

  release_ = release;
  expected_sha256_.clear();
  if (!CanInstall() || release.installer_url.isEmpty()) {
    QDesktopServices::openUrl(release.page_url);
    return;
  }
  Cancel();
  if (release.checksum_url.isEmpty()) {
    DownloadInstaller();
    return;
  }
  reply_ = Get(release.checksum_url);
  QObject::connect(reply_, &QNetworkReply::finished, this, &Updater::ChecksumReplyFinished);

}

void Updater::ChecksumReplyFinished() {

  QNetworkReply *reply = reply_;
  reply_ = nullptr;
  if (!reply) return;
  reply->deleteLater();
  if (reply->error() != QNetworkReply::NoError) {
    Q_EMIT DownloadFailed(tr("Couldn't download the installer's checksum: %1").arg(reply->errorString()));
    return;
  }
  // "<64 hex>  ryTunesSetup-....exe"
  const QRegularExpressionMatch match = QRegularExpression(u"\\b([0-9a-fA-F]{64})\\b"_s).match(QString::fromUtf8(reply->readAll()));
  if (!match.hasMatch()) {
    Q_EMIT DownloadFailed(tr("The installer's checksum file couldn't be read."));
    return;
  }
  expected_sha256_ = match.captured(1).toLower();
  DownloadInstaller();

}

void Updater::DownloadInstaller() {

  const QString directory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
  installer_path_ = QDir(directory).filePath(release_.installer_name.isEmpty() ? u"ryTunesSetup-build%1.exe"_s.arg(release_.build) : release_.installer_name);
  QFile::remove(installer_path_);

  reply_ = Get(release_.installer_url);
  QFile *file = new QFile(installer_path_, reply_);
  if (!file->open(QIODevice::WriteOnly)) {
    Cancel();
    Q_EMIT DownloadFailed(tr("Couldn't write %1.").arg(QDir::toNativeSeparators(installer_path_)));
    return;
  }
  // Written as it arrives, the installer is large.
  QObject::connect(reply_, &QNetworkReply::readyRead, this, [this, file]() { if (reply_) file->write(reply_->readAll()); });
  QObject::connect(reply_, &QNetworkReply::downloadProgress, this, &Updater::DownloadProgress);
  QObject::connect(reply_, &QNetworkReply::finished, this, [file]() { file->close(); });
  QObject::connect(reply_, &QNetworkReply::finished, this, &Updater::InstallerReplyFinished);

}

void Updater::InstallerReplyFinished() {

  QNetworkReply *reply = reply_;
  reply_ = nullptr;
  if (!reply) return;
  if (QFile *file = reply->findChild<QFile*>()) {
    file->write(reply->readAll());
    file->close();
  }
  reply->deleteLater();
  if (reply->error() != QNetworkReply::NoError) {
    QFile::remove(installer_path_);
    Q_EMIT DownloadFailed(tr("Couldn't download the installer: %1").arg(reply->errorString()));
    return;
  }

  if (!expected_sha256_.isEmpty()) {
    QFile file(installer_path_);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || QString::fromLatin1(hash.result().toHex()) != expected_sha256_) {
      file.close();
      QFile::remove(installer_path_);
      Q_EMIT DownloadFailed(tr("The downloaded installer doesn't match its checksum, so it wasn't run. Try again later."));
      return;
    }
  }

  RunInstaller();

}

void Updater::RunInstaller() {

  qLog(Info) << "Starting the ryTunes installer" << installer_path_;
  if (!QProcess::startDetached(installer_path_, QStringList())) {
    Q_EMIT DownloadFailed(tr("Couldn't start the installer %1.").arg(QDir::toNativeSeparators(installer_path_)));
    return;
  }
  Q_EMIT InstallerStarted();
  // The installer replaces the running files, so ryTunes closes.
  QTimer::singleShot(500, qApp, &QApplication::quit);

}

void Updater::CheckOnStartup(SharedPtr<NetworkAccessManager> network, QWidget *parent_window) {

  Settings s;
  s.beginGroup(kSettingsGroup);
  const bool enabled = s.value(kCheckAutomatically, true).toBool();
  const qint64 last_check = s.value(kLastCheck, 0).toLongLong();
  s.endGroup();
  // Local builds don't nag, they can still check from the settings.
  if (!enabled || CurrentBuild() <= 0 || QDateTime::currentSecsSinceEpoch() - last_check < kCheckIntervalSecs) return;

  Updater *updater = new Updater(network, parent_window);
  QObject::connect(updater, &Updater::CheckFailed, updater, &QObject::deleteLater);
  QObject::connect(updater, &Updater::CheckFinished, updater, [updater, parent_window](const bool update_available, const Release &release) {
    Settings settings;
    settings.beginGroup(kSettingsGroup);
    const int skipped = settings.value(kSkippedBuild, 0).toInt();
    settings.endGroup();
    if (update_available && release.build != skipped) {
      PromptForRelease(updater, release, parent_window);
    }
    else {
      updater->deleteLater();
    }
  });
  QTimer::singleShot(kStartupDelayMs, updater, &Updater::Check);

}

void Updater::PromptForRelease(Updater *updater, const Release &release, QWidget *parent_window) {

  QMessageBox *box = new QMessageBox(parent_window);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setWindowTitle(tr("ryTunes update"));
  box->setText(tr("ryTunes build %1 is available. You have %2.").arg(release.build).arg(CurrentBuild() > 0 ? tr("build %1").arg(CurrentBuild()) : tr("a development build")));
  QString notes = release.notes.trimmed();
  if (notes.length() > 600) notes = notes.left(600) + u"…"_s;
  box->setInformativeText(notes);
  QPushButton *install = box->addButton(CanInstall() ? tr("Install now") : tr("Open download page"), QMessageBox::AcceptRole);
  QPushButton *skip = box->addButton(tr("Skip this build"), QMessageBox::RejectRole);
  box->addButton(tr("Later"), QMessageBox::RejectRole);
  install->setProperty("primary", true);
  QObject::connect(box, &QMessageBox::buttonClicked, updater, [updater, box, install, skip, release, parent_window](QAbstractButton *button) {
    if (button == install) {
      if (CanInstall()) {
        QProgressDialog *progress = new QProgressDialog(tr("Downloading ryTunes build %1…").arg(release.build), tr("Cancel"), 0, 100, parent_window);
        progress->setAttribute(Qt::WA_DeleteOnClose);
        progress->setWindowTitle(tr("ryTunes update"));
        progress->setMinimumDuration(0);
        progress->setValue(0);
        QObject::connect(updater, &Updater::DownloadProgress, progress, [progress](const qint64 received, const qint64 total) {
          if (total > 0) progress->setValue(static_cast<int>(received * 100 / total));
        });
        QObject::connect(progress, &QProgressDialog::canceled, updater, [updater]() { updater->Cancel(); updater->deleteLater(); });
        QObject::connect(updater, &Updater::InstallerStarted, progress, &QProgressDialog::close);
        QObject::connect(updater, &Updater::DownloadFailed, progress, &QProgressDialog::close);
      }
      QObject::connect(updater, &Updater::DownloadFailed, parent_window, [parent_window, updater](const QString &error) {
        QMessageBox::warning(parent_window, tr("ryTunes update"), error);
        updater->deleteLater();
      });
      updater->DownloadAndInstall(release);
      if (!CanInstall()) updater->deleteLater();
    }
    else {
      if (button == skip) {
        Settings s;
        s.beginGroup(kSettingsGroup);
        s.setValue(kSkippedBuild, release.build);
        s.endGroup();
      }
      updater->deleteLater();
    }
    Q_UNUSED(box)
  });
  box->show();

}

}  // namespace RyTunes
