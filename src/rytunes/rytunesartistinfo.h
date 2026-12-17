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

#ifndef RYTUNESARTISTINFO_H
#define RYTUNESARTISTINFO_H

#include <functional>

#include <QObject>
#include <QList>
#include <QHash>
#include <QSet>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QTimer>
#include <QJsonObject>
#include <QJsonDocument>

#include "includes/shared_ptr.h"

class QNetworkReply;
class NetworkAccessManager;

namespace RyTunes {

// What the artist pages show about an artist, from free sources without keys:
// MusicBrainz (facts, discography), ListenBrainz (top recordings), Cover Art Archive (covers) and Wikipedia through Wikidata (bio, photo).
namespace ArtistInfo {

struct ReleaseGroup {
  QString mbid;
  QString title;
  QString type;  // Album, EP or Single.
  QStringList secondary_types;  // Compilation, Live, Remix…
  QString date;  // "1997-05-21", "1997" or empty.
  int year() const { return date.left(4).toInt(); }
  QUrl CoverUrl(const int size = 250) const;
};

struct TopRecording {
  QString mbid;
  QString title;
  QString release_name;
  QString caa_release_mbid;
  qint64 caa_id = 0;
  qint64 listen_count = 0;
  qint64 length_ms = 0;
  QUrl CoverUrl(const int size = 250) const;
};

struct Info {
  bool valid = false;
  QString mbid;
  QString name;
  QString type;  // Person, Group…
  QString country;
  QString area;
  QString begin_area;
  QString begin;  // "1985" or "1985-01-01".
  QString end;
  bool ended = false;
  QString disambiguation;
  QStringList genres;
  QUrl homepage;
  QUrl wikidata;
  QUrl wikipedia;  // The article.
  QString bio;  // The article's introduction.
  QUrl image;
  QList<ReleaseGroup> release_groups;
  QList<TopRecording> top_recordings;
  qint64 fetched = 0;  // Seconds since the epoch.

  // "Group · Abingdon, England · 1985–present · alternative rock, art rock"
  QString FactsText() const;
  QUrl MusicBrainzUrl() const;
};

// Picks the artist from a MusicBrainz artist search: the best scored one with the same name.
QString PickArtist(const QJsonObject &search, const QString &name);
// The artist lookup with inc=url-rels+genres.
void ParseArtist(const QJsonObject &json, Info *info);
// A release-group browse, newest first, without bootlegs of the same title twice.
QList<ReleaseGroup> ParseReleaseGroups(const QJsonObject &json);
// ListenBrainz' top-recordings-for-artist.
QList<TopRecording> ParseTopRecordings(const QJsonDocument &json);
// The English Wikipedia title from a Wikidata entity.
QString ParseWikidataEnwikiTitle(const QJsonObject &json);
// The Wikipedia REST page summary: extract, image and page URL.
void ParseWikipediaSummary(const QJsonObject &json, Info *info);

QJsonObject ToJson(const Info &info);
Info FromJson(const QJsonObject &json);

}  // namespace ArtistInfo

// Fetches the info about artists, and keeps it in a cache on disk for two weeks.
// MusicBrainz requests are spaced a second apart, as MusicBrainz asks of applications.
class ArtistInfoFetcher : public QObject {
  Q_OBJECT

 public:
  explicit ArtistInfoFetcher(SharedPtr<NetworkAccessManager> network, QObject *parent = nullptr);

  static constexpr char kSettingsGroup[] = "ryTunes";
  static constexpr char kEnabled[] = "artist_info_online";
  static bool IsEnabled();

  // The cached info (valid or not), Fetch() gets it when it isn't cached or is old.
  ArtistInfo::Info Cached(const QString &name) const;
  void Fetch(const QString &name, const QString &mbid = QString());
  bool IsFetching(const QString &name) const { return jobs_.contains(Key(name)); }

  static QString Key(const QString &name) { return name.trimmed().toLower(); }
  static QByteArray UserAgent();

 Q_SIGNALS:
  void Fetched(const QString &name, const RyTunes::ArtistInfo::Info &info);
  void FetchFailed(const QString &name, const QString &error);

 private:
  struct Job {
    QString name;
    ArtistInfo::Info info;
    int pending = 0;
    QString error;
  };
  using Callback = std::function<void(QNetworkReply *reply)>;
  void Get(const QUrl &url, Callback callback, const bool musicbrainz);
  void StartNextMusicBrainzRequest();
  void LookUpArtist(const QString &key);
  void FetchDetails(const QString &key);
  void Done(const QString &key);
  QString CachePath(const QString &name) const;
  void Save(const ArtistInfo::Info &info, const QString &name) const;

 private:
  SharedPtr<NetworkAccessManager> network_;
  QHash<QString, Job> jobs_;
  QQueue<std::function<void()>> musicbrainz_queue_;
  QTimer musicbrainz_timer_;
  mutable QHash<QString, ArtistInfo::Info> memory_cache_;
};

}  // namespace RyTunes

#endif  // RYTUNESARTISTINFO_H
