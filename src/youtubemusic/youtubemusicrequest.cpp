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

#include <QDateTime>
#include <QUrl>
#include <QUrlQuery>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonParseError>

#include "core/logging.h"
#include "core/networkaccessmanager.h"
#include "youtubemusicservice.h"
#include "youtubemusicrequest.h"
#include "youtubemusicparser.h"

using namespace Qt::Literals::StringLiterals;
using namespace YouTubeMusicParser;

namespace {
constexpr int kMaxConcurrentRequests = 4;
constexpr char kOrigin[] = "https://music.youtube.com";
constexpr char kUserAgent[] = "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:128.0) Gecko/20100101 Firefox/128.0";
}  // namespace

YouTubeMusicRequest::YouTubeMusicRequest(YouTubeMusicService *service, const SharedPtr<NetworkAccessManager> network, const Type type, QObject *parent)
    : QObject(parent),
      service_(service),
      network_(network),
      type_(type),
      query_id_(-1),
      finished_(false),
      cancelled_(false),
      pending_requests_(0),
      total_requests_(0),
      completed_requests_(0) {}

YouTubeMusicRequest::~YouTubeMusicRequest() {
  Cancel();
}

void YouTubeMusicRequest::Cancel() {

  cancelled_ = true;
  browse_queue_.clear();
  const QList<QNetworkReply*> replies = replies_;
  replies_.clear();
  for (QNetworkReply *reply : replies) {
    QObject::disconnect(reply, nullptr, this, nullptr);
    if (reply->isRunning()) reply->abort();
    reply->deleteLater();
  }

}

QJsonObject YouTubeMusicRequest::Context() {

  // The client version only needs a plausible recent date, the same as ytmusicapi does.
  const QString client_version = u"1."_s + QDateTime::currentDateTimeUtc().toString(u"yyyyMMdd"_s) + u".01.00"_s;
  const QJsonObject client{
    {u"clientName"_s, u"WEB_REMIX"_s},
    {u"clientVersion"_s, client_version},
    {u"hl"_s, u"en"_s},
    {u"gl"_s, u"US"_s},
  };
  return QJsonObject{{u"client"_s, client}, {u"user"_s, QJsonObject()}};

}

void YouTubeMusicRequest::Post(const QString &endpoint, QJsonObject body, const JsonCallback &callback) {

  QJsonObject context = Context();
  if (!service_->visitor_data().isEmpty()) {
    QJsonObject client = context.value("client"_L1).toObject();
    client.insert(u"visitorData"_s, service_->visitor_data());
    context.insert(u"client"_s, client);
  }
  body.insert(u"context"_s, context);

  QUrl url(QLatin1String(kApiUrl) + u'/' + endpoint);
  QUrlQuery url_query;
  url_query.addQueryItem(u"prettyPrint"_s, u"false"_s);
  url.setQuery(url_query);

  QNetworkRequest network_request(url);
  network_request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  network_request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
  network_request.setHeader(QNetworkRequest::UserAgentHeader, QLatin1String(kUserAgent));
  network_request.setRawHeader("Origin", kOrigin);
  network_request.setRawHeader("Referer", QByteArray(kOrigin) + '/');
  if (!service_->visitor_data().isEmpty()) {
    network_request.setRawHeader("X-Goog-Visitor-Id", service_->visitor_data().toUtf8());
  }
  network_request.setTransferTimeout(20000);

  QNetworkReply *reply = network_->post(network_request, QJsonDocument(body).toJson(QJsonDocument::Compact));
  replies_ << reply;
  ++pending_requests_;
  QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, callback]() { ReplyFinished(reply, callback); });

}

void YouTubeMusicRequest::ReplyFinished(QNetworkReply *reply, const JsonCallback &callback) {

  if (!replies_.contains(reply)) return;
  replies_.removeAll(reply);
  reply->deleteLater();
  --pending_requests_;

  if (cancelled_) return;

  const QByteArray data = reply->readAll();
  QString error;
  QJsonObject json;

  if (reply->error() != QNetworkReply::NoError && data.isEmpty()) {
    error = u"%1 (%2)"_s.arg(reply->errorString()).arg(reply->error());
  }
  else {
    QJsonParseError json_error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &json_error);
    if (json_error.error != QJsonParseError::NoError || !document.isObject()) {
      error = u"Could not parse YouTube Music reply: %1"_s.arg(json_error.errorString());
    }
    else {
      json = document.object();
      if (json.contains("error"_L1)) {
        const QJsonObject obj_error = json.value("error"_L1).toObject();
        error = u"YouTube Music error %1: %2"_s.arg(obj_error.value("code"_L1).toInt()).arg(obj_error.value("message"_L1).toString());
      }
      const QString visitor_data = json.value("responseContext"_L1).toObject().value("visitorData"_L1).toString();
      if (!visitor_data.isEmpty()) service_->set_visitor_data(visitor_data);
    }
  }

  if (!error.isEmpty()) qLog(Error) << "YouTubeMusic:" << error;

  callback(json, error);

}

void YouTubeMusicRequest::Search(const int query_id, const QString &text) {

  query_id_ = query_id;
  search_text_ = text;

  Q_EMIT UpdateStatus(query_id_, tr("Searching..."));
  Q_EMIT UpdateProgress(query_id_, 0);

  SearchFilter filter = SearchFilter::Songs;
  switch (type_) {
    case Type::SearchSongs:
      filter = SearchFilter::Songs;
      break;
    case Type::SearchAlbums:
      filter = SearchFilter::Albums;
      break;
    case Type::SearchArtists:
      filter = SearchFilter::Artists;
      break;
  }

  QJsonObject body{{u"query"_s, text}, {u"params"_s, SearchParams(filter)}};
  Post(u"search"_s, body, [this](const QJsonObject &json, const QString &error) { SearchFinished(json, error); });

}

void YouTubeMusicRequest::SearchFinished(const QJsonObject &json, const QString &error) {

  if (!error.isEmpty()) {
    errors_ << error;
    Finish();
    return;
  }

  switch (type_) {
    case Type::SearchSongs:{
      QList<Track> tracks = ParseSearchSongs(json);
      if (tracks.count() > service_->songssearchlimit()) tracks = tracks.mid(0, service_->songssearchlimit());
      SongList songs;
      for (const Track &track : std::as_const(tracks)) {
        if (!track.available) continue;
        songs << TrackToSong(track, service_->url_scheme());
      }
      AddSongs(songs);
      Finish();
      return;
    }
    case Type::SearchAlbums:{
      QList<Album> albums = ParseSearchAlbums(json);
      if (albums.count() > service_->albumssearchlimit()) albums = albums.mid(0, service_->albumssearchlimit());
      if (albums.isEmpty()) {
        Finish();
        return;
      }
      Q_EMIT UpdateStatus(query_id_, tr("Receiving albums..."));
      for (const Album &album : std::as_const(albums)) QueueAlbum(album);
      FlushQueue();
      return;
    }
    case Type::SearchArtists:{
      QList<ArtistResult> artists = ParseSearchArtists(json);
      if (artists.count() > service_->artistssearchlimit()) artists = artists.mid(0, service_->artistssearchlimit());
      if (artists.isEmpty()) {
        Finish();
        return;
      }
      Q_EMIT UpdateStatus(query_id_, tr("Receiving artists..."));
      for (const ArtistResult &artist : std::as_const(artists)) QueueArtist(artist);
      FlushQueue();
      return;
    }
  }

}

void YouTubeMusicRequest::BrowseAlbum(const int query_id, const QString &browse_id) {

  query_id_ = query_id;
  Post(u"browse"_s, QJsonObject{{u"browseId"_s, browse_id}}, [this, browse_id](const QJsonObject &json, const QString &error) {
    if (cancelled_) return;
    if (!error.isEmpty()) {
      Q_EMIT AlbumBrowsed(query_id_, Album(), SongList(), error);
      return;
    }
    Album album = ParseAlbumPage(json, browse_id);
    const QString album_artist = JoinArtists(album.artists);
    SongList songs;
    for (const Track &track : std::as_const(album.tracks)) songs << TrackToSong(track, service_->url_scheme(), album_artist);
    Q_EMIT AlbumBrowsed(query_id_, album, songs, songs.isEmpty() ? tr("The album has no songs that can be played.") : QString());
  });

}

void YouTubeMusicRequest::BrowseArtist(const int query_id, const QString &artist_id) {

  query_id_ = query_id;
  Post(u"browse"_s, QJsonObject{{u"browseId"_s, artist_id}}, [this](const QJsonObject &json, const QString &error) {
    if (cancelled_) return;
    if (!error.isEmpty()) {
      Q_EMIT ArtistBrowsed(query_id_, QList<Album>(), error);
      return;
    }
    const QList<Album> albums = ParseArtistAlbums(json);
    Q_EMIT ArtistBrowsed(query_id_, albums, albums.isEmpty() ? tr("No albums were found for this artist.") : QString());
  });

}

void YouTubeMusicRequest::QueueAlbum(const Album &album) {

  browse_queue_.enqueue(PendingBrowse{album.browse_id, JoinArtists(album.artists), false});
  ++total_requests_;
  Q_EMIT ProgressSetMaximum(query_id_, total_requests_);

}

void YouTubeMusicRequest::QueueArtist(const ArtistResult &artist) {

  browse_queue_.enqueue(PendingBrowse{artist.browse_id, artist.name, true});
  ++total_requests_;
  Q_EMIT ProgressSetMaximum(query_id_, total_requests_);

}

void YouTubeMusicRequest::FlushQueue() {

  while (!cancelled_ && pending_requests_ < kMaxConcurrentRequests && !browse_queue_.isEmpty()) {
    const PendingBrowse browse = browse_queue_.dequeue();
    QJsonObject body{{u"browseId"_s, browse.browse_id}};
    if (browse.artist) {
      Post(u"browse"_s, body, [this](const QJsonObject &json, const QString &error) { ArtistReceived(json, error); });
    }
    else {
      const QString browse_id = browse.browse_id;
      const QString album_artist = browse.album_artist;
      Post(u"browse"_s, body, [this, browse_id, album_artist](const QJsonObject &json, const QString &error) { AlbumReceived(browse_id, album_artist, json, error); });
    }
  }

  CheckFinished();

}

void YouTubeMusicRequest::ArtistReceived(const QJsonObject &json, const QString &error) {

  ++completed_requests_;
  Q_EMIT UpdateProgress(query_id_, completed_requests_);

  if (!error.isEmpty()) {
    errors_ << error;
  }
  else {
    QList<Album> albums = ParseArtistAlbums(json);
    if (albums.count() > service_->albums_per_artist()) albums = albums.mid(0, service_->albums_per_artist());
    for (const Album &album : std::as_const(albums)) QueueAlbum(album);
  }

  FlushQueue();

}

void YouTubeMusicRequest::AlbumReceived(const QString &browse_id, const QString &album_artist, const QJsonObject &json, const QString &error) {

  ++completed_requests_;
  Q_EMIT UpdateProgress(query_id_, completed_requests_);

  if (!error.isEmpty()) {
    errors_ << error;
  }
  else {
    const Album album = ParseAlbumPage(json, browse_id);
    const QString effective_album_artist = album.artists.isEmpty() ? album_artist : JoinArtists(album.artists);
    SongList songs;
    for (const Track &track : album.tracks) {
      songs << TrackToSong(track, service_->url_scheme(), effective_album_artist);
    }
    AddSongs(songs);
  }

  FlushQueue();

}

void YouTubeMusicRequest::AddSongs(const SongList &songs) {

  if (songs.isEmpty()) return;

  SongMap songs_available;
  for (const Song &song : songs) {
    // A video can be on several albums, the key includes the album so each album keeps its tracks.
    const QString key = song.album_id().isEmpty() ? song.song_id() : song.album_id() + u'/' + song.song_id();
    songs_.insert(key, song);
    songs_available.insert(key, song);
  }
  Q_EMIT SongsAvailable(query_id_, songs_available);

}

void YouTubeMusicRequest::CheckFinished() {

  if (!finished_ && pending_requests_ == 0 && browse_queue_.isEmpty()) {
    Finish();
  }

}

void YouTubeMusicRequest::Finish() {

  if (finished_ || cancelled_) return;
  finished_ = true;

  QString error;
  if (songs_.isEmpty()) {
    if (!errors_.isEmpty()) error = errors_.first();
    else error = tr("No match.");
  }

  Q_EMIT Results(query_id_, songs_, error);

}
