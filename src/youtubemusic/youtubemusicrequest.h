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

#ifndef YOUTUBEMUSICREQUEST_H
#define YOUTUBEMUSICREQUEST_H

#include <functional>

#include <QObject>
#include <QList>
#include <QQueue>
#include <QString>
#include <QJsonObject>

#include "includes/shared_ptr.h"
#include "core/song.h"
#include "youtubemusicparser.h"

class QNetworkReply;
class NetworkAccessManager;
class YouTubeMusicService;

// Runs one search: the search request, then the album and artist browse requests needed to list the songs.
class YouTubeMusicRequest : public QObject {
  Q_OBJECT

 public:
  enum class Type {
    SearchSongs,
    SearchAlbums,
    SearchArtists,
  };

  explicit YouTubeMusicRequest(YouTubeMusicService *service, const SharedPtr<NetworkAccessManager> network, const Type type, QObject *parent = nullptr);
  ~YouTubeMusicRequest() override;

  void Search(const int query_id, const QString &text);
  void Cancel();

  // One album page (browse ID starting with MPRE) with its tracks, or an artist's albums and singles (channel ID), for the ryTunes YouTube Music pages.
  void BrowseAlbum(const int query_id, const QString &browse_id);
  void BrowseArtist(const int query_id, const QString &artist_id);

  static constexpr char kApiUrl[] = "https://music.youtube.com/youtubei/v1";

  // Builds the JSON body with the WEB_REMIX client context, public for the tests.
  static QJsonObject Context();

 Q_SIGNALS:
  void Results(const int id, const SongMap &songs, const QString &error);
  void AlbumBrowsed(const int id, const YouTubeMusicParser::Album &album, const SongList &songs, const QString &error);
  void ArtistBrowsed(const int id, const QList<YouTubeMusicParser::Album> &albums, const QString &error);
  void SongsAvailable(const int id, const SongMap &songs);
  void UpdateStatus(const int id, const QString &text);
  void ProgressSetMaximum(const int id, const int max);
  void UpdateProgress(const int id, const int progress);

 private:
  using JsonCallback = std::function<void(const QJsonObject &json, const QString &error)>;

  void Post(const QString &endpoint, QJsonObject body, const JsonCallback &callback);
  void ReplyFinished(QNetworkReply *reply, const JsonCallback &callback);

  void SearchFinished(const QJsonObject &json, const QString &error);
  void QueueAlbum(const YouTubeMusicParser::Album &album);
  void QueueArtist(const YouTubeMusicParser::ArtistResult &artist);
  void FlushQueue();
  void AlbumReceived(const QString &browse_id, const QString &album_artist, const QJsonObject &json, const QString &error);
  void ArtistReceived(const QJsonObject &json, const QString &error);
  void AddSongs(const SongList &songs);
  void CheckFinished();
  void Finish();

  YouTubeMusicService *service_;
  const SharedPtr<NetworkAccessManager> network_;
  const Type type_;

  int query_id_;
  QString search_text_;
  bool finished_;
  bool cancelled_;
  int pending_requests_;
  int total_requests_;
  int completed_requests_;

  struct PendingBrowse {
    QString browse_id;
    QString album_artist;
    bool artist;
  };
  QQueue<PendingBrowse> browse_queue_;
  QList<QNetworkReply*> replies_;

  SongMap songs_;
  QStringList errors_;
};

#endif  // YOUTUBEMUSICREQUEST_H
