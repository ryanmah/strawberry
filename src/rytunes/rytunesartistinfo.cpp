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

#include <algorithm>

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QJsonArray>
#include <QJsonValue>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "version.h"
#include "core/logging.h"
#include "core/settings.h"
#include "core/networkaccessmanager.h"

#include "rytunesartistinfo.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace ArtistInfo {

namespace {

constexpr int kCacheVersion = 1;

QString Normalized(const QString &text) {
  // Lower case letters and digits only, for comparing names and titles.
  QString result;
  for (const QChar c : text.toLower()) {
    if (c.isLetterOrNumber()) result += c;
  }
  return result;
}

}  // namespace

QUrl ReleaseGroup::CoverUrl(const int size) const {
  return QUrl(u"https://coverartarchive.org/release-group/%1/front-%2"_s.arg(mbid).arg(size));
}

QUrl TopRecording::CoverUrl(const int size) const {
  if (caa_release_mbid.isEmpty() || caa_id <= 0) return QUrl();
  return QUrl(u"https://coverartarchive.org/release/%1/%2-%3.jpg"_s.arg(caa_release_mbid).arg(caa_id).arg(size));
}

QString Info::FactsText() const {

  QStringList parts;
  if (!type.isEmpty() && type != "Other"_L1) parts << QObject::tr(type.toUtf8().constData());
  const QString place = begin_area.isEmpty() ? area : (area.isEmpty() || area == begin_area ? begin_area : begin_area + u", "_s + area);
  if (!place.isEmpty()) parts << place;
  if (!begin.isEmpty()) {
    const QString from = begin.left(4);
    const QString to = ended ? end.left(4) : QObject::tr("present");
    parts << (type == "Person"_L1 && !ended ? QObject::tr("born %1").arg(from) : from + u"–"_s + to);
  }
  if (!genres.isEmpty()) parts << genres.mid(0, 3).join(u", "_s);
  return parts.join(u" · "_s);

}

QUrl Info::MusicBrainzUrl() const {
  return mbid.isEmpty() ? QUrl() : QUrl(u"https://musicbrainz.org/artist/"_s + mbid);
}

QString PickArtist(const QJsonObject &search, const QString &name) {

  // An exact name match with a good score, otherwise the top result when it scores very well.
  const QJsonArray artists = search["artists"_L1].toArray();
  const QString wanted = Normalized(name);
  QString best;
  int best_score = -1;
  for (const QJsonValue &value : artists) {
    const QJsonObject artist = value.toObject();
    const int score = artist["score"_L1].toInt();
    const bool same_name = Normalized(artist["name"_L1].toString()) == wanted || Normalized(artist["sort-name"_L1].toString()) == wanted;
    const QJsonArray aliases = artist["aliases"_L1].toArray();
    bool alias = false;
    for (const QJsonValue &a : aliases) alias = alias || Normalized(a.toObject()["name"_L1].toString()) == wanted;
    if ((same_name || alias) && score >= 80 && score > best_score) {
      best = artist["id"_L1].toString();
      best_score = score;
    }
  }
  if (best.isEmpty() && !artists.isEmpty() && artists.first().toObject()["score"_L1].toInt() >= 98) {
    best = artists.first().toObject()["id"_L1].toString();
  }
  return best;

}

void ParseArtist(const QJsonObject &json, Info *info) {

  info->mbid = json["id"_L1].toString();
  info->name = json["name"_L1].toString();
  info->type = json["type"_L1].toString();
  info->country = json["country"_L1].toString();
  info->area = json["area"_L1].toObject()["name"_L1].toString();
  info->begin_area = json["begin-area"_L1].toObject()["name"_L1].toString();
  const QJsonObject life_span = json["life-span"_L1].toObject();
  info->begin = life_span["begin"_L1].toString();
  info->end = life_span["end"_L1].toString();
  info->ended = life_span["ended"_L1].toBool();
  info->disambiguation = json["disambiguation"_L1].toString();

  // Genres by votes, or the tags when there are no genres.
  QList<QPair<int, QString>> genres;
  const QJsonArray genre_array = json["genres"_L1].toArray().isEmpty() ? json["tags"_L1].toArray() : json["genres"_L1].toArray();
  for (const QJsonValue &value : genre_array) {
    const QJsonObject genre = value.toObject();
    if (genre["count"_L1].toInt() > 0) genres << qMakePair(genre["count"_L1].toInt(), genre["name"_L1].toString());
  }
  std::stable_sort(genres.begin(), genres.end(), [](const QPair<int, QString> &a, const QPair<int, QString> &b) { return a.first > b.first; });
  info->genres.clear();
  for (const QPair<int, QString> &genre : std::as_const(genres)) info->genres << genre.second;

  const QJsonArray relations = json["relations"_L1].toArray();
  for (const QJsonValue &value : relations) {
    const QJsonObject relation = value.toObject();
    if (relation["ended"_L1].toBool()) continue;
    const QString type = relation["type"_L1].toString();
    const QUrl url(relation["url"_L1].toObject()["resource"_L1].toString());
    if (type == "official homepage"_L1 && info->homepage.isEmpty()) info->homepage = url;
    else if (type == "wikidata"_L1 && info->wikidata.isEmpty()) info->wikidata = url;
    else if (type == "wikipedia"_L1 && info->wikipedia.isEmpty() && url.host().startsWith("en."_L1)) info->wikipedia = url;
  }
  info->valid = !info->mbid.isEmpty();

}

QList<ReleaseGroup> ParseReleaseGroups(const QJsonObject &json) {

  QList<ReleaseGroup> groups;
  QSet<QString> seen;
  const QJsonArray array = json["release-groups"_L1].toArray();
  for (const QJsonValue &value : array) {
    const QJsonObject object = value.toObject();
    ReleaseGroup group;
    group.mbid = object["id"_L1].toString();
    group.title = object["title"_L1].toString();
    group.type = object["primary-type"_L1].toString();
    group.date = object["first-release-date"_L1].toString();
    const QJsonArray secondary = object["secondary-types"_L1].toArray();
    for (const QJsonValue &s : secondary) group.secondary_types << s.toString();
    if (group.mbid.isEmpty() || group.title.isEmpty()) continue;
    if (group.type != "Album"_L1 && group.type != "EP"_L1 && group.type != "Single"_L1) continue;
    const QString key = group.type + Normalized(group.title) + group.secondary_types.join(u',');
    if (seen.contains(key)) continue;
    seen.insert(key);
    groups << group;
  }
  // Newest first, undated last.
  std::stable_sort(groups.begin(), groups.end(), [](const ReleaseGroup &a, const ReleaseGroup &b) {
    if (a.date.isEmpty() != b.date.isEmpty()) return b.date.isEmpty();
    return a.date > b.date;
  });
  return groups;

}

QList<TopRecording> ParseTopRecordings(const QJsonDocument &json) {

  QList<TopRecording> recordings;
  QSet<QString> seen;
  const QJsonArray array = json.isArray() ? json.array() : json.object()["payload"_L1].toArray();
  for (const QJsonValue &value : array) {
    const QJsonObject object = value.toObject();
    TopRecording recording;
    recording.mbid = object["recording_mbid"_L1].toString();
    recording.title = object["recording_name"_L1].toString();
    recording.release_name = object["release_name"_L1].toString();
    recording.caa_release_mbid = object["caa_release_mbid"_L1].toString();
    recording.caa_id = object["caa_id"_L1].toVariant().toLongLong();
    recording.listen_count = object["total_listen_count"_L1].toVariant().toLongLong();
    recording.length_ms = object["length"_L1].toVariant().toLongLong();
    if (recording.title.isEmpty()) continue;
    // The same song is often listed once per version, the most played stays.
    const QString key = Normalized(recording.title);
    if (seen.contains(key)) continue;
    seen.insert(key);
    recordings << recording;
  }
  return recordings;

}

QString ParseWikidataEnwikiTitle(const QJsonObject &json) {
  const QJsonObject entities = json["entities"_L1].toObject();
  for (auto it = entities.constBegin(); it != entities.constEnd(); ++it) {
    const QString title = it.value().toObject()["sitelinks"_L1].toObject()["enwiki"_L1].toObject()["title"_L1].toString();
    if (!title.isEmpty()) return title;
  }
  return QString();
}

void ParseWikipediaSummary(const QJsonObject &json, Info *info) {
  if (json["type"_L1].toString() == "disambiguation"_L1) return;
  info->bio = json["extract"_L1].toString();
  const QString image = json["originalimage"_L1].toObject()["source"_L1].toString();
  const QString thumbnail = json["thumbnail"_L1].toObject()["source"_L1].toString();
  // The thumbnail is big enough for the page and much smaller to load.
  info->image = QUrl(thumbnail.isEmpty() ? image : thumbnail);
  const QString page = json["content_urls"_L1].toObject()["desktop"_L1].toObject()["page"_L1].toString();
  if (!page.isEmpty()) info->wikipedia = QUrl(page);
}

QJsonObject ToJson(const Info &info) {

  QJsonArray groups;
  for (const ReleaseGroup &group : info.release_groups) {
    groups << QJsonObject{{u"mbid"_s, group.mbid}, {u"title"_s, group.title}, {u"type"_s, group.type}, {u"secondary"_s, QJsonArray::fromStringList(group.secondary_types)}, {u"date"_s, group.date}};
  }
  QJsonArray recordings;
  for (const TopRecording &recording : info.top_recordings) {
    recordings << QJsonObject{{u"mbid"_s, recording.mbid}, {u"title"_s, recording.title}, {u"release"_s, recording.release_name}, {u"caa_release"_s, recording.caa_release_mbid}, {u"caa_id"_s, QString::number(recording.caa_id)}, {u"listens"_s, QString::number(recording.listen_count)}, {u"length"_s, QString::number(recording.length_ms)}};
  }
  return QJsonObject{
    {u"version"_s, kCacheVersion}, {u"valid"_s, info.valid}, {u"mbid"_s, info.mbid}, {u"name"_s, info.name}, {u"type"_s, info.type},
    {u"country"_s, info.country}, {u"area"_s, info.area}, {u"begin_area"_s, info.begin_area}, {u"begin"_s, info.begin}, {u"end"_s, info.end}, {u"ended"_s, info.ended},
    {u"disambiguation"_s, info.disambiguation}, {u"genres"_s, QJsonArray::fromStringList(info.genres)},
    {u"homepage"_s, info.homepage.toString()}, {u"wikidata"_s, info.wikidata.toString()}, {u"wikipedia"_s, info.wikipedia.toString()},
    {u"bio"_s, info.bio}, {u"image"_s, info.image.toString()}, {u"release_groups"_s, groups}, {u"top_recordings"_s, recordings},
    {u"fetched"_s, QString::number(info.fetched)},
  };

}

Info FromJson(const QJsonObject &json) {

  Info info;
  if (json["version"_L1].toInt() != kCacheVersion) return info;
  info.valid = json["valid"_L1].toBool();
  info.mbid = json["mbid"_L1].toString();
  info.name = json["name"_L1].toString();
  info.type = json["type"_L1].toString();
  info.country = json["country"_L1].toString();
  info.area = json["area"_L1].toString();
  info.begin_area = json["begin_area"_L1].toString();
  info.begin = json["begin"_L1].toString();
  info.end = json["end"_L1].toString();
  info.ended = json["ended"_L1].toBool();
  info.disambiguation = json["disambiguation"_L1].toString();
  for (const QJsonValue &genre : json["genres"_L1].toArray()) info.genres << genre.toString();
  info.homepage = QUrl(json["homepage"_L1].toString());
  info.wikidata = QUrl(json["wikidata"_L1].toString());
  info.wikipedia = QUrl(json["wikipedia"_L1].toString());
  info.bio = json["bio"_L1].toString();
  info.image = QUrl(json["image"_L1].toString());
  for (const QJsonValue &value : json["release_groups"_L1].toArray()) {
    const QJsonObject object = value.toObject();
    ReleaseGroup group;
    group.mbid = object["mbid"_L1].toString();
    group.title = object["title"_L1].toString();
    group.type = object["type"_L1].toString();
    group.date = object["date"_L1].toString();
    for (const QJsonValue &s : object["secondary"_L1].toArray()) group.secondary_types << s.toString();
    info.release_groups << group;
  }
  for (const QJsonValue &value : json["top_recordings"_L1].toArray()) {
    const QJsonObject object = value.toObject();
    TopRecording recording;
    recording.mbid = object["mbid"_L1].toString();
    recording.title = object["title"_L1].toString();
    recording.release_name = object["release"_L1].toString();
    recording.caa_release_mbid = object["caa_release"_L1].toString();
    recording.caa_id = object["caa_id"_L1].toString().toLongLong();
    recording.listen_count = object["listens"_L1].toString().toLongLong();
    recording.length_ms = object["length"_L1].toString().toLongLong();
    info.top_recordings << recording;
  }
  info.fetched = json["fetched"_L1].toString().toLongLong();
  return info;

}

}  // namespace ArtistInfo

namespace {

constexpr int kMusicBrainzIntervalMsec = 1100;
constexpr qint64 kCacheMaxAgeSecs = 60LL * 60 * 24 * 14;
constexpr qint64 kFailedRetrySecs = 60LL * 60 * 24;

}  // namespace

ArtistInfoFetcher::ArtistInfoFetcher(SharedPtr<NetworkAccessManager> network, QObject *parent) : QObject(parent), network_(network) {

  musicbrainz_timer_.setSingleShot(true);
  musicbrainz_timer_.setInterval(kMusicBrainzIntervalMsec);
  QObject::connect(&musicbrainz_timer_, &QTimer::timeout, this, &ArtistInfoFetcher::StartNextMusicBrainzRequest);

}

bool ArtistInfoFetcher::IsEnabled() {
  Settings s;
  s.beginGroup(kSettingsGroup);
  const bool enabled = s.value(kEnabled, true).toBool();
  s.endGroup();
  return enabled;
}

QByteArray ArtistInfoFetcher::UserAgent() {
  // MusicBrainz asks for an application name, version and contact.
  return "ryTunes/" + QByteArray::number(RYTUNES_BUILD) + " ( https://github.com/ryanmah/strawberry )";
}

QString ArtistInfoFetcher::CachePath(const QString &name) const {
  const QString hash = QString::fromLatin1(QCryptographicHash::hash(Key(name).toUtf8(), QCryptographicHash::Sha1).toHex());
  return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/rytunes/artists/"_s + hash + u".json"_s;
}

ArtistInfo::Info ArtistInfoFetcher::Cached(const QString &name) const {

  const QString key = Key(name);
  if (const auto it = memory_cache_.constFind(key); it != memory_cache_.constEnd()) return it.value();
  QFile file(CachePath(name));
  if (!file.open(QIODevice::ReadOnly)) return ArtistInfo::Info();
  const ArtistInfo::Info info = ArtistInfo::FromJson(QJsonDocument::fromJson(file.readAll()).object());
  memory_cache_.insert(key, info);
  return info;

}

void ArtistInfoFetcher::Save(const ArtistInfo::Info &info, const QString &name) const {
  memory_cache_.insert(Key(name), info);
  const QString path = CachePath(name);
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(ArtistInfo::ToJson(info)).toJson(QJsonDocument::Compact));
}

void ArtistInfoFetcher::Fetch(const QString &name, const QString &mbid) {

  if (name.trimmed().isEmpty() || !IsEnabled()) return;
  const QString key = Key(name);
  if (jobs_.contains(key)) return;

  // Fresh enough? A failed lookup is tried again after a day.
  const ArtistInfo::Info cached = Cached(name);
  const qint64 age = QDateTime::currentSecsSinceEpoch() - cached.fetched;
  if (cached.fetched > 0 && age < (cached.valid ? kCacheMaxAgeSecs : kFailedRetrySecs)) return;

  Job job;
  job.name = name;
  job.info.mbid = mbid;
  jobs_.insert(key, job);
  if (mbid.isEmpty()) LookUpArtist(key);
  else FetchDetails(key);

}

void ArtistInfoFetcher::Get(const QUrl &url, Callback callback, const bool musicbrainz) {

  auto start = [this, url, callback]() {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(UserAgent()));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = network_->get(request);
    QObject::connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
      reply->deleteLater();
      callback(reply);
    });
  };
  if (!musicbrainz) {
    start();
    return;
  }
  musicbrainz_queue_.enqueue(start);
  if (!musicbrainz_timer_.isActive()) StartNextMusicBrainzRequest();

}

void ArtistInfoFetcher::StartNextMusicBrainzRequest() {
  if (musicbrainz_queue_.isEmpty()) return;
  musicbrainz_queue_.dequeue()();
  musicbrainz_timer_.start();
}

void ArtistInfoFetcher::LookUpArtist(const QString &key) {

  QUrl url(u"https://musicbrainz.org/ws/2/artist"_s);
  QUrlQuery query;
  query.addQueryItem(u"query"_s, u"artist:\"%1\""_s.arg(QString(jobs_[key].name).replace(u'"', u' ')));
  query.addQueryItem(u"limit"_s, u"5"_s);
  query.addQueryItem(u"fmt"_s, u"json"_s);
  url.setQuery(query);
  ++jobs_[key].pending;
  Get(url, [this, key](QNetworkReply *reply) {
    if (!jobs_.contains(key)) return;
    Job &job = jobs_[key];
    --job.pending;
    if (reply->error() != QNetworkReply::NoError) {
      job.error = reply->errorString();
    }
    else {
      job.info.mbid = ArtistInfo::PickArtist(QJsonDocument::fromJson(reply->readAll()).object(), job.name);
      if (!job.info.mbid.isEmpty()) {
        FetchDetails(key);
        return;
      }
    }
    Done(key);
  }, true);

}

void ArtistInfoFetcher::FetchDetails(const QString &key) {

  Job &job = jobs_[key];
  const QString mbid = job.info.mbid;

  // MusicBrainz: the artist with its links and genres, then the discography. Then Wikidata and Wikipedia for the bio and photo.
  job.pending += 3;
  Get(QUrl(u"https://musicbrainz.org/ws/2/artist/%1?inc=url-rels+genres+tags&fmt=json"_s.arg(mbid)), [this, key](QNetworkReply *reply) {
    if (!jobs_.contains(key)) return;
    Job &j = jobs_[key];
    --j.pending;
    if (reply->error() != QNetworkReply::NoError) {
      j.error = reply->errorString();
      Done(key);
      return;
    }
    ArtistInfo::ParseArtist(QJsonDocument::fromJson(reply->readAll()).object(), &j.info);
    // The Wikipedia title from Wikidata, or from a direct Wikipedia link.
    auto fetch_summary = [this, key](const QString &title) {
      if (title.isEmpty() || !jobs_.contains(key)) return;
      ++jobs_[key].pending;
      Get(QUrl(u"https://en.wikipedia.org/api/rest_v1/page/summary/"_s + QString::fromLatin1(QUrl::toPercentEncoding(QString(title).replace(u' ', u'_')))), [this, key](QNetworkReply *summary_reply) {
        if (!jobs_.contains(key)) return;
        Job &jj = jobs_[key];
        --jj.pending;
        if (summary_reply->error() == QNetworkReply::NoError) ArtistInfo::ParseWikipediaSummary(QJsonDocument::fromJson(summary_reply->readAll()).object(), &jj.info);
        Done(key);
      }, false);
    };
    if (!j.info.wikidata.isEmpty()) {
      const QString qid = j.info.wikidata.path().section(u'/', -1);
      ++j.pending;
      Get(QUrl(u"https://www.wikidata.org/wiki/Special:EntityData/%1.json"_s.arg(qid)), [this, key, fetch_summary](QNetworkReply *wikidata_reply) {
        if (!jobs_.contains(key)) return;
        --jobs_[key].pending;
        if (wikidata_reply->error() == QNetworkReply::NoError) fetch_summary(ArtistInfo::ParseWikidataEnwikiTitle(QJsonDocument::fromJson(wikidata_reply->readAll()).object()));
        Done(key);
      }, false);
    }
    else if (!j.info.wikipedia.isEmpty()) {
      fetch_summary(QUrl::fromPercentEncoding(j.info.wikipedia.path().section(u'/', -1).toUtf8()));
    }
    Done(key);
  }, true);

  Get(QUrl(u"https://musicbrainz.org/ws/2/release-group?artist=%1&type=album|ep|single&limit=100&fmt=json"_s.arg(mbid)), [this, key](QNetworkReply *reply) {
    if (!jobs_.contains(key)) return;
    Job &j = jobs_[key];
    --j.pending;
    if (reply->error() == QNetworkReply::NoError) j.info.release_groups = ArtistInfo::ParseReleaseGroups(QJsonDocument::fromJson(reply->readAll()).object());
    Done(key);
  }, true);

  Get(QUrl(u"https://api.listenbrainz.org/1/popularity/top-recordings-for-artist/%1"_s.arg(mbid)), [this, key](QNetworkReply *reply) {
    if (!jobs_.contains(key)) return;
    Job &j = jobs_[key];
    --j.pending;
    if (reply->error() == QNetworkReply::NoError) j.info.top_recordings = ArtistInfo::ParseTopRecordings(QJsonDocument::fromJson(reply->readAll())).mid(0, 25);
    Done(key);
  }, false);

}

void ArtistInfoFetcher::Done(const QString &key) {

  // Called after every reply, finishes the job once nothing is pending.
  if (!jobs_.contains(key) || jobs_[key].pending > 0) return;
  Job job = jobs_.take(key);
  job.info.fetched = QDateTime::currentSecsSinceEpoch();
  if (!job.info.valid && !job.error.isEmpty()) {
    // Network errors aren't cached, the next visit tries again.
    qLog(Warning) << "ryTunes: couldn't get the info about" << job.name << job.error;
    Q_EMIT FetchFailed(job.name, job.error);
    return;
  }
  Save(job.info, job.name);
  Q_EMIT Fetched(job.name, job.info);

}

}  // namespace RyTunes
