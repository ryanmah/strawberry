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

#include <initializer_list>

#include <QVariant>
#include <QJsonValue>
#include <QRegularExpression>
#include <QStringList>
#include <QSet>

#include "core/song.h"
#include "youtubemusicparser.h"

using namespace Qt::Literals::StringLiterals;

namespace YouTubeMusicParser {

namespace {

constexpr char kMRLIR[] = "musicResponsiveListItemRenderer";
constexpr char kMTRIR[] = "musicTwoRowItemRenderer";

// A path element is either an object key or an array index.
struct Key {
  Key(const char *k) : key(QString::fromLatin1(k)), index(-1) {}  // NOLINT(google-explicit-constructor)
  Key(const int i) : index(i) {}  // NOLINT(google-explicit-constructor)
  QString key;
  int index;
};

QJsonValue Nav(const QJsonValue &root, std::initializer_list<Key> path) {

  QJsonValue value = root;
  for (const Key &k : path) {
    if (k.index >= 0) {
      if (!value.isArray()) return QJsonValue();
      const QJsonArray array = value.toArray();
      if (k.index >= array.count()) return QJsonValue();
      value = array.at(k.index);
    }
    else {
      if (!value.isObject()) return QJsonValue();
      const QJsonObject object = value.toObject();
      if (!object.contains(k.key)) return QJsonValue();
      value = object.value(k.key);
    }
  }
  return value;

}

QString NavString(const QJsonValue &root, std::initializer_list<Key> path) {
  return Nav(root, path).toString();
}

// Returns the runs of a flex column, or an empty array.
QJsonArray FlexColumnRuns(const QJsonObject &item, const int index) {
  return Nav(item, {"flexColumns", index, "musicResponsiveListItemFlexColumnRenderer", "text", "runs"}).toArray();
}

QString FlexColumnText(const QJsonObject &item, const int index, const int run = 0) {
  const QJsonArray runs = FlexColumnRuns(item, index);
  if (run >= runs.count()) return QString();
  return runs.at(run).toObject().value("text"_L1).toString();
}

QJsonArray Thumbnails(const QJsonValue &item) {
  QJsonArray thumbnails = Nav(item, {"thumbnail", "musicThumbnailRenderer", "thumbnail", "thumbnails"}).toArray();
  if (thumbnails.isEmpty()) thumbnails = Nav(item, {"thumbnailRenderer", "musicThumbnailRenderer", "thumbnail", "thumbnails"}).toArray();
  if (thumbnails.isEmpty()) thumbnails = Nav(item, {"thumbnail", "croppedSquareThumbnailRenderer", "thumbnail", "thumbnails"}).toArray();
  return thumbnails;
}

// The list items of all the music shelves of a search response.
QList<QJsonObject> SearchListItems(const QJsonObject &response) {

  QJsonValue results = Nav(response, {"contents", "tabbedSearchResultsRenderer", "tabs", 0, "tabRenderer", "content"});
  if (results.isUndefined() || results.isNull()) results = response.value("contents"_L1);

  QList<QJsonObject> items;
  const QJsonArray sections = Nav(results, {"sectionListRenderer", "contents"}).toArray();
  for (const QJsonValue &section : sections) {
    QJsonArray contents = Nav(section, {"musicShelfRenderer", "contents"}).toArray();
    if (contents.isEmpty()) contents = Nav(section, {"itemSectionRenderer", "contents"}).toArray();
    for (const QJsonValue &content : std::as_const(contents)) {
      const QJsonObject item = content.toObject().value(QLatin1String(kMRLIR)).toObject();
      if (!item.isEmpty()) items << item;
    }
  }

  return items;

}

bool IsSeparator(const QJsonObject &run) {
  return run.value("text"_L1).toString().trimmed() == u"•"_s;
}

bool IsDuration(const QString &text) {
  static const QRegularExpression regex(u"^(\\d+:)*\\d+:\\d+$"_s);
  return regex.match(text).hasMatch();
}

bool IsYear(const QString &text) {
  static const QRegularExpression regex(u"^\\d{4}$"_s);
  return regex.match(text).hasMatch();
}

// The requests use hl=en, so view and play counts look like "1.2M plays" or "345K views".
bool IsViews(const QString &text) {
  static const QRegularExpression regex(u"^[\\d.,]+[KMB]?\\s+(plays?|views?|streams?)$"_s, QRegularExpression::CaseInsensitiveOption);
  return regex.match(text).hasMatch();
}

QString BrowseId(const QJsonValue &run) {
  return NavString(run, {"navigationEndpoint", "browseEndpoint", "browseId"});
}

struct ParsedRuns {
  QList<Artist> artists;
  QString album;
  QString album_id;
  qint64 duration_sec = 0;
  int year = 0;
};

// Parses runs like "Artist • Album • 3:45" or "Album • Artist • 2019", every other run is a separator.
ParsedRuns ParseRuns(QJsonArray runs, const bool skip_type_spec) {

  if (skip_type_spec && runs.count() > 2) {
    const QJsonObject first = runs.at(0).toObject();
    const QString first_text = first.value("text"_L1).toString();
    // The requests use hl=en, so the type label is one of these English words, an unlinked artist name like "Franklin" is kept.
    static const QStringList type_labels{u"Song"_s, u"Video"_s, u"Album"_s, u"Single"_s, u"EP"_s, u"Playlist"_s, u"Artist"_s, u"Episode"_s, u"Podcast"_s, u"Profile"_s, u"Station"_s};
    if (!first.contains("navigationEndpoint"_L1) && IsSeparator(runs.at(1).toObject()) && type_labels.contains(first_text)) {
      runs.removeFirst();
      runs.removeFirst();
    }
  }

  ParsedRuns parsed;
  for (qint64 i = 0; i < runs.count(); ++i) {
    const QJsonObject run = runs.at(i).toObject();
    if (IsSeparator(run)) continue;
    const QString text = run.value("text"_L1).toString();
    if (text.trimmed().isEmpty() || text == u", "_s || text == u" & "_s) continue;
    if (run.contains("navigationEndpoint"_L1)) {
      const QString id = BrowseId(run);
      if (id.startsWith("MPRE"_L1) || id.contains("release_detail"_L1)) {
        parsed.album = text;
        parsed.album_id = id;
      }
      else {
        parsed.artists << Artist{text, id};
      }
    }
    else if (IsDuration(text)) {
      parsed.duration_sec = ParseDuration(text);
    }
    else if (IsYear(text)) {
      parsed.year = text.toInt();
    }
    else if (IsViews(text)) {
      continue;
    }
    else {
      parsed.artists << Artist{text, QString()};
    }
  }

  return parsed;

}

QList<Artist> ParseArtistRuns(const QJsonArray &runs) {

  QList<Artist> artists;
  for (const QJsonValue &value : runs) {
    const QJsonObject run = value.toObject();
    const QString text = run.value("text"_L1).toString();
    if (IsSeparator(run) || text.trimmed().isEmpty() || text == u", "_s || text == u" & "_s) continue;
    artists << Artist{text, BrowseId(run)};
  }
  return artists;

}

QString PlayButtonVideoId(const QJsonObject &item) {
  return NavString(item, {"overlay", "musicItemThumbnailOverlayRenderer", "content", "musicPlayButtonRenderer", "playNavigationEndpoint", "watchEndpoint", "videoId"});
}

bool IsGreyedOut(const QJsonObject &item) {
  return item.value("musicItemRendererDisplayPolicy"_L1).toString() == "MUSIC_ITEM_RENDERER_DISPLAY_POLICY_GREY_OUT"_L1;
}

}  // namespace

QString SearchParams(const SearchFilter filter) {

  // "EgWKAQ" + filter + "AWoMEA4QChADEAQQCRAF", see ytmusicapi get_search_params().
  QString param2;
  switch (filter) {
    case SearchFilter::Songs:
      param2 = u"II"_s;
      break;
    case SearchFilter::Albums:
      param2 = u"IY"_s;
      break;
    case SearchFilter::Artists:
      param2 = u"Ig"_s;
      break;
  }
  return u"EgWKAQ"_s + param2 + u"AWoMEA4QChADEAQQCRAF"_s;

}

qint64 ParseDuration(const QString &text) {

  const QStringList parts = text.trimmed().split(u':');
  qint64 seconds = 0;
  for (const QString &part : parts) {
    bool ok = false;
    const int value = part.toInt(&ok);
    if (!ok) return 0;
    seconds = seconds * 60 + value;
  }
  return seconds;

}

QUrl BestThumbnail(const QJsonArray &thumbnails, const int size) {

  QString url;
  int width = -1;
  for (const QJsonValue &value : thumbnails) {
    const QJsonObject thumbnail = value.toObject();
    const int w = thumbnail.value("width"_L1).toInt();
    if (w >= width) {
      width = w;
      url = thumbnail.value("url"_L1).toString();
    }
  }
  if (url.isEmpty()) return QUrl();

  // Album art comes from lh3.googleusercontent.com / yt3.ggpht.com with a size suffix like "=w120-h120-l90-rj".
  static const QRegularExpression size_regex(u"=w\\d+-h\\d+[^/]*$"_s);
  if ((url.contains("googleusercontent.com"_L1) || url.contains("ggpht.com"_L1)) && size_regex.match(url).hasMatch()) {
    url.replace(size_regex, u"=w%1-h%1-l90-rj"_s.arg(size));
  }

  return QUrl(url);

}

QString JoinArtists(const QList<Artist> &artists) {

  QStringList names;
  for (const Artist &artist : artists) names << artist.name;
  return names.join(", "_L1);

}

QList<Track> ParseSearchSongs(const QJsonObject &response) {

  QList<Track> tracks;
  const QList<QJsonObject> items = SearchListItems(response);
  for (const QJsonObject &item : items) {
    Track track;
    track.video_id = PlayButtonVideoId(item);
    if (track.video_id.isEmpty()) {
      track.video_id = NavString(FlexColumnRuns(item, 0).at(0), {"navigationEndpoint", "watchEndpoint", "videoId"});
    }
    if (track.video_id.isEmpty()) continue;
    track.title = FlexColumnText(item, 0);
    QJsonArray runs = FlexColumnRuns(item, 1);
    const QJsonArray runs2 = FlexColumnRuns(item, 2);
    if (!runs2.isEmpty()) {
      runs.append(QJsonObject{{u"text"_s, u" • "_s}});
      for (const QJsonValue &run : runs2) runs.append(run);
    }
    const ParsedRuns parsed = ParseRuns(runs, true);
    track.artists = parsed.artists;
    track.album = parsed.album;
    track.album_id = parsed.album_id;
    track.duration_sec = parsed.duration_sec;
    track.year = parsed.year;
    track.thumbnail = BestThumbnail(Thumbnails(item));
    track.available = !IsGreyedOut(item);
    tracks << track;
  }

  return tracks;

}

QList<Album> ParseSearchAlbums(const QJsonObject &response) {

  QList<Album> albums;
  const QList<QJsonObject> items = SearchListItems(response);
  for (const QJsonObject &item : items) {
    Album album;
    album.browse_id = BrowseId(item);
    if (!album.browse_id.startsWith("MPRE"_L1)) continue;
    album.title = FlexColumnText(item, 0);
    album.type = FlexColumnText(item, 1);
    const ParsedRuns parsed = ParseRuns(FlexColumnRuns(item, 1), true);
    album.artists = parsed.artists;
    album.year = parsed.year;
    album.thumbnail = BestThumbnail(Thumbnails(item));
    albums << album;
  }

  return albums;

}

QList<ArtistResult> ParseSearchArtists(const QJsonObject &response) {

  QList<ArtistResult> artists;
  const QList<QJsonObject> items = SearchListItems(response);
  for (const QJsonObject &item : items) {
    ArtistResult artist;
    artist.browse_id = BrowseId(item);
    if (!artist.browse_id.startsWith("UC"_L1) && !artist.browse_id.startsWith("MPLA"_L1)) continue;
    artist.name = FlexColumnText(item, 0);
    artist.thumbnail = BestThumbnail(Thumbnails(item));
    artists << artist;
  }

  return artists;

}

Album ParseAlbumPage(const QJsonObject &response, const QString &browse_id) {

  Album album;
  album.browse_id = browse_id;

  const QJsonValue two_column = Nav(response, {"contents", "twoColumnBrowseResultsRenderer"});
  const QJsonValue header = Nav(two_column, {"tabs", 0, "tabRenderer", "content", "sectionListRenderer", "contents", 0, "musicResponsiveHeaderRenderer"});

  album.title = NavString(header, {"title", "runs", 0, "text"});
  album.type = NavString(header, {"subtitle", "runs", 0, "text"});
  QJsonArray subtitle_runs = Nav(header, {"subtitle", "runs"}).toArray();
  if (subtitle_runs.count() > 2) {
    subtitle_runs.removeFirst();
    subtitle_runs.removeFirst();
    album.year = ParseRuns(subtitle_runs, false).year;
  }
  album.artists = ParseArtistRuns(Nav(header, {"straplineTextOne", "runs"}).toArray());
  album.thumbnail = BestThumbnail(Thumbnails(header));

  const QJsonArray contents = Nav(two_column, {"secondaryContents", "sectionListRenderer", "contents", 0, "musicShelfRenderer", "contents"}).toArray();
  int position = 0;
  for (const QJsonValue &content : contents) {
    const QJsonObject item = content.toObject().value(QLatin1String(kMRLIR)).toObject();
    if (item.isEmpty()) continue;
    ++position;
    Track track;
    track.video_id = PlayButtonVideoId(item);
    if (track.video_id.isEmpty()) {
      track.video_id = NavString(FlexColumnRuns(item, 0).at(0), {"navigationEndpoint", "watchEndpoint", "videoId"});
    }
    track.available = !IsGreyedOut(item) && !track.video_id.isEmpty();
    if (!track.available) continue;
    track.title = FlexColumnText(item, 0);
    track.artists = ParseArtistRuns(FlexColumnRuns(item, 1));
    if (track.artists.isEmpty()) track.artists = album.artists;
    bool ok = false;
    const int index = NavString(item, {"index", "runs", 0, "text"}).toInt(&ok);
    track.track = ok && index > 0 ? index : position;
    QString duration = NavString(item, {"fixedColumns", 0, "musicResponsiveListItemFixedColumnRenderer", "text", "runs", 0, "text"});
    if (duration.isEmpty()) duration = NavString(item, {"fixedColumns", 0, "musicResponsiveListItemFixedColumnRenderer", "text", "simpleText"});
    track.duration_sec = ParseDuration(duration);
    track.album = album.title;
    track.album_id = album.browse_id;
    track.year = album.year;
    track.thumbnail = album.thumbnail;
    album.tracks << track;
  }

  return album;

}

QList<Album> ParseArtistAlbums(const QJsonObject &response) {

  QList<Album> albums;
  QSet<QString> seen;

  const QJsonValue header_title = Nav(response, {"header", "musicImmersiveHeaderRenderer", "title", "runs", 0, "text"});
  const QString artist_name = header_title.isString() ? header_title.toString() : NavString(response, {"header", "musicVisualHeaderRenderer", "title", "runs", 0, "text"});

  const QJsonArray sections = Nav(response, {"contents", "singleColumnBrowseResultsRenderer", "tabs", 0, "tabRenderer", "content", "sectionListRenderer", "contents"}).toArray();
  for (const QJsonValue &section : sections) {
    const QJsonArray contents = Nav(section, {"musicCarouselShelfRenderer", "contents"}).toArray();
    for (const QJsonValue &content : contents) {
      const QJsonObject item = content.toObject().value(QLatin1String(kMTRIR)).toObject();
      if (item.isEmpty()) continue;
      QString browse_id = NavString(item, {"navigationEndpoint", "browseEndpoint", "browseId"});
      if (browse_id.isEmpty()) browse_id = BrowseId(Nav(item, {"title", "runs", 0}));
      if (!browse_id.startsWith("MPRE"_L1) || seen.contains(browse_id)) continue;
      seen.insert(browse_id);
      Album album;
      album.browse_id = browse_id;
      album.title = NavString(item, {"title", "runs", 0, "text"});
      const QJsonArray subtitle_runs = Nav(item, {"subtitle", "runs"}).toArray();
      for (const QJsonValue &run : subtitle_runs) {
        const QString text = run.toObject().value("text"_L1).toString();
        if (IsYear(text)) album.year = text.toInt();
      }
      if (!subtitle_runs.isEmpty() && !IsYear(subtitle_runs.at(0).toObject().value("text"_L1).toString())) album.type = subtitle_runs.at(0).toObject().value("text"_L1).toString();
      else album.type = u"Album"_s;
      if (!artist_name.isEmpty()) album.artists << Artist{artist_name, QString()};
      album.thumbnail = BestThumbnail(Thumbnails(item));
      albums << album;
    }
  }

  return albums;

}

Song TrackToSong(const Track &track, const QString &url_scheme, const QString &album_artist) {

  Song song(Song::Source::YouTubeMusic);

  QUrl url;
  url.setScheme(url_scheme);
  url.setPath(track.video_id);

  const QString artist = JoinArtists(track.artists);

  song.set_song_id(track.video_id);
  song.set_title(track.title);
  song.set_artist(artist.isEmpty() ? album_artist : artist);
  if (!album_artist.isEmpty() && album_artist != song.artist()) song.set_albumartist(album_artist);
  song.set_album(track.album);
  song.set_album_id(track.album_id);
  if (!track.artists.isEmpty()) song.set_artist_id(track.artists.first().id);
  if (track.track > 0) song.set_track(track.track);
  if (track.year > 0) song.set_year(track.year);
  song.set_url(url);
  song.set_length_nanosec(track.duration_sec * 1000000000LL);
  if (track.thumbnail.isValid()) song.set_art_automatic(track.thumbnail);
  song.set_directory_id(0);
  song.set_filetype(Song::FileType::Stream);
  song.set_filesize(0);
  song.set_mtime(0);
  song.set_ctime(0);
  song.set_valid(true);

  return song;

}

}  // namespace YouTubeMusicParser
