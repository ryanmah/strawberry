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

#include "config.h"

#include "gtest_include.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

#include "core/song.h"
#include "youtubemusic/youtubemusicparser.h"
#include "youtubemusic/youtubemusicdownloader.h"

using namespace Qt::Literals::StringLiterals;
using namespace YouTubeMusicParser;

namespace {

// Real anonymous InnerTube responses (hl=en, gl=US) captured in December 2026, trimmed to the fields the parser reads.
QJsonObject Fixture(const char *name) {
  QFile file(u":/youtubemusic_responses.json"_s);
  if (!file.open(QIODevice::ReadOnly)) return QJsonObject();
  return QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String(name)).toObject();
}

TEST(YouTubeMusicParserTest, SearchSongs) {

  const QList<Track> tracks = ParseSearchSongs(Fixture("songs"));
  ASSERT_EQ(tracks.count(), 3);

  EXPECT_EQ(tracks[0].video_id, u"4D7u5KF7SP8"_s);
  EXPECT_EQ(tracks[0].title, u"Get Lucky (feat. Pharrell Williams and Nile Rodgers)"_s);
  EXPECT_EQ(JoinArtists(tracks[0].artists), u"Daft Punk, Pharrell Williams, Nile Rodgers"_s);
  EXPECT_EQ(tracks[0].album, u"Random Access Memories"_s);
  EXPECT_EQ(tracks[0].album_id, u"MPREb_K8qWMWVqXGi"_s);
  EXPECT_EQ(tracks[0].duration_sec, 370);
  EXPECT_TRUE(tracks[0].thumbnail.toString().endsWith(u"=w544-h544-l90-rj"_s));

  // An artist without a link is kept, it's not a type label like "Song".
  EXPECT_EQ(JoinArtists(tracks[2].artists), u"Franklin"_s);
  EXPECT_EQ(tracks[2].album, u"Dance"_s);
  EXPECT_EQ(tracks[2].duration_sec, 221);

}

TEST(YouTubeMusicParserTest, SearchAlbums) {

  const QList<Album> albums = ParseSearchAlbums(Fixture("albums"));
  ASSERT_EQ(albums.count(), 3);
  EXPECT_EQ(albums[0].browse_id, u"MPREb_K8qWMWVqXGi"_s);
  EXPECT_EQ(albums[0].title, u"Random Access Memories"_s);
  EXPECT_EQ(albums[0].type, u"Album"_s);
  EXPECT_EQ(JoinArtists(albums[0].artists), u"Daft Punk"_s);
  EXPECT_EQ(albums[0].year, 2013);
  EXPECT_EQ(albums[1].title, u"Discovery"_s);
  EXPECT_EQ(albums[1].year, 2001);

}

TEST(YouTubeMusicParserTest, SearchArtists) {

  const QList<ArtistResult> artists = ParseSearchArtists(Fixture("artists"));
  ASSERT_EQ(artists.count(), 3);
  EXPECT_EQ(artists[0].browse_id, u"UCRr1xG_2WIDs18a6cIiCxeA"_s);
  EXPECT_EQ(artists[0].name, u"Daft Punk"_s);

}

TEST(YouTubeMusicParserTest, AlbumPage) {

  const Album album = ParseAlbumPage(Fixture("album"), u"MPREb_K8qWMWVqXGi"_s);
  EXPECT_EQ(album.title, u"Random Access Memories"_s);
  EXPECT_EQ(album.type, u"Album"_s);
  EXPECT_EQ(JoinArtists(album.artists), u"Daft Punk"_s);
  EXPECT_EQ(album.year, 2013);
  ASSERT_EQ(album.tracks.count(), 6);
  EXPECT_EQ(album.tracks[0].track, 1);
  EXPECT_EQ(album.tracks[0].video_id, u"IluRBvnYMoY"_s);
  EXPECT_EQ(album.tracks[0].title, u"Give Life Back to Music"_s);
  EXPECT_EQ(album.tracks[0].duration_sec, 276);
  EXPECT_EQ(album.tracks[0].album, album.title);
  EXPECT_EQ(album.tracks[4].track, 5);
  EXPECT_EQ(JoinArtists(album.tracks[4].artists), u"Daft Punk, Julian Casablancas"_s);

}

TEST(YouTubeMusicParserTest, ArtistAlbums) {

  const QList<Album> albums = ParseArtistAlbums(Fixture("artist"));
  ASSERT_EQ(albums.count(), 6);
  EXPECT_EQ(albums[1].browse_id, u"MPREb_K8qWMWVqXGi"_s);
  EXPECT_EQ(albums[1].year, 2013);
  EXPECT_EQ(albums[1].type, u"Album"_s);
  EXPECT_EQ(albums[3].type, u"Single"_s);
  EXPECT_EQ(JoinArtists(albums[0].artists), u"Daft Punk"_s);

}

TEST(YouTubeMusicParserTest, TrackToSong) {

  const Album album = ParseAlbumPage(Fixture("album"), u"MPREb_K8qWMWVqXGi"_s);
  const Song song = TrackToSong(album.tracks[4], u"ytmusic"_s, u"Daft Punk"_s);
  EXPECT_EQ(song.source(), Song::Source::YouTubeMusic);
  EXPECT_EQ(song.url(), QUrl(u"ytmusic:a5uQMwRMHcs"_s));
  EXPECT_EQ(song.artist(), u"Daft Punk, Julian Casablancas"_s);
  EXPECT_EQ(song.albumartist(), u"Daft Punk"_s);
  EXPECT_EQ(song.track(), 5);
  EXPECT_EQ(song.year(), 2013);
  EXPECT_EQ(Song::SourceFromURL(song.url()), Song::Source::YouTubeMusic);

}

TEST(YouTubeMusicParserTest, DownloadPath) {

  Song song(Song::Source::YouTubeMusic);
  song.set_song_id(u"abc"_s);
  song.set_title(u"Instant Crush: Live?"_s);
  song.set_artist(u"Daft Punk"_s);
  song.set_album(u"Random Access Memories"_s);
  song.set_track(5);
  EXPECT_EQ(YouTubeMusicDownloader::RelativeBasePath(song), u"Daft Punk/Random Access Memories/05 - Instant Crush_ Live_"_s);

  song.set_album(QString());
  EXPECT_EQ(YouTubeMusicDownloader::RelativeBasePath(song), u"Daft Punk/Singles/Instant Crush_ Live_"_s);

  EXPECT_EQ(YouTubeMusicDownloader::SanitizeFilename(u"AC/DC..."_s), u"AC_DC"_s);

}

TEST(YouTubeMusicParserTest, Duration) {
  EXPECT_EQ(ParseDuration(u"3:41"_s), 221);
  EXPECT_EQ(ParseDuration(u"1:02:03"_s), 3723);
  EXPECT_EQ(ParseDuration(u"abc"_s), 0);
}

}  // namespace
