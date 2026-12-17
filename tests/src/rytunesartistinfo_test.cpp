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

#include "gtest_include.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "rytunes/rytunesartistinfo.h"

using namespace RyTunes::ArtistInfo;
using namespace Qt::Literals::StringLiterals;

namespace {

// Trimmed responses in the shape of the MusicBrainz, ListenBrainz, Wikidata and Wikipedia APIs.

constexpr char kSearch[] = R"json({"artists":[
  {"id":"a74b1b7f-71a5-4011-9441-d0b5e4122711","score":100,"name":"Radiohead","sort-name":"Radiohead"},
  {"id":"11111111-0000-0000-0000-000000000000","score":62,"name":"Radiohead Tribute Band"}]})json";

constexpr char kSearchAmbiguous[] = R"json({"artists":[
  {"id":"22222222-0000-0000-0000-000000000000","score":91,"name":"Velvet Statics"},
  {"id":"33333333-0000-0000-0000-000000000000","score":85,"name":"The Velvet Static"}]})json";

constexpr char kArtist[] = R"json({"id":"a74b1b7f-71a5-4011-9441-d0b5e4122711","name":"Radiohead","type":"Group","country":"GB",
  "area":{"name":"United Kingdom"},"begin-area":{"name":"Abingdon"},
  "life-span":{"begin":"1991","end":null,"ended":false},"disambiguation":"",
  "genres":[{"name":"art rock","count":12},{"name":"alternative rock","count":30},{"name":"electronic","count":0}],
  "relations":[
    {"type":"official homepage","ended":false,"url":{"resource":"https://www.radiohead.com/"}},
    {"type":"wikidata","ended":false,"url":{"resource":"https://www.wikidata.org/wiki/Q44190"}},
    {"type":"wikipedia","ended":false,"url":{"resource":"https://fr.wikipedia.org/wiki/Radiohead"}}]})json";

constexpr char kReleaseGroups[] = R"json({"release-group-count":5,"release-groups":[
  {"id":"rg-okc","title":"OK Computer","primary-type":"Album","secondary-types":[],"first-release-date":"1997-05-21"},
  {"id":"rg-irb","title":"In Rainbows","primary-type":"Album","secondary-types":[],"first-release-date":"2007-10-10"},
  {"id":"rg-okc2","title":"OK Computer","primary-type":"Album","secondary-types":[],"first-release-date":"1997"},
  {"id":"rg-live","title":"I Might Be Wrong","primary-type":"Album","secondary-types":["Live"],"first-release-date":"2001-11-12"},
  {"id":"rg-other","title":"Something","primary-type":"Broadcast","secondary-types":[],"first-release-date":"2003"},
  {"id":"rg-creep","title":"Creep","primary-type":"Single","secondary-types":[],"first-release-date":""}]})json";

constexpr char kTopRecordings[] = R"json([
  {"recording_mbid":"r1","recording_name":"Creep","release_name":"Pablo Honey","caa_release_mbid":"rel1","caa_id":123,"total_listen_count":5000000,"length":238000},
  {"recording_mbid":"r2","recording_name":"Creep","release_name":"Creep (single)","total_listen_count":100},
  {"recording_mbid":"r3","recording_name":"Karma Police","release_name":"OK Computer","total_listen_count":4000000,"length":264000}])json";

constexpr char kWikidata[] = R"json({"entities":{"Q44190":{"sitelinks":{"enwiki":{"site":"enwiki","title":"Radiohead"}}}}})json";

constexpr char kSummary[] = R"json({"type":"standard","title":"Radiohead","extract":"Radiohead are an English rock band formed in Abingdon in 1985.",
  "thumbnail":{"source":"https://upload.wikimedia.org/thumb/320px-Radiohead.jpg","width":320,"height":213},
  "originalimage":{"source":"https://upload.wikimedia.org/Radiohead.jpg"},
  "content_urls":{"desktop":{"page":"https://en.wikipedia.org/wiki/Radiohead"}}})json";

QJsonObject Object(const char *json) { return QJsonDocument::fromJson(QByteArray(json)).object(); }

}  // namespace

TEST(RyTunesArtistInfoTest, PicksTheArtistWithTheSameName) {
  EXPECT_EQ(PickArtist(Object(kSearch), u"Radiohead"_s), u"a74b1b7f-71a5-4011-9441-d0b5e4122711"_s);
  EXPECT_EQ(PickArtist(Object(kSearch), u"radiohead"_s), u"a74b1b7f-71a5-4011-9441-d0b5e4122711"_s);
  // No result with the same name and no near-perfect score: no guess.
  EXPECT_TRUE(PickArtist(Object(kSearchAmbiguous), u"Velvet Static"_s).isEmpty());
}

TEST(RyTunesArtistInfoTest, ParsesTheArtist) {
  Info info;
  ParseArtist(Object(kArtist), &info);
  EXPECT_TRUE(info.valid);
  EXPECT_EQ(info.name, u"Radiohead"_s);
  EXPECT_EQ(info.type, u"Group"_s);
  EXPECT_EQ(info.begin_area, u"Abingdon"_s);
  EXPECT_EQ(info.begin, u"1991"_s);
  EXPECT_FALSE(info.ended);
  // By votes, genres without votes are left out.
  EXPECT_EQ(info.genres, QStringList() << u"alternative rock"_s << u"art rock"_s);
  EXPECT_EQ(info.homepage, QUrl(u"https://www.radiohead.com/"_s));
  EXPECT_EQ(info.wikidata, QUrl(u"https://www.wikidata.org/wiki/Q44190"_s));
  // Only the English Wikipedia is used.
  EXPECT_TRUE(info.wikipedia.isEmpty());
  EXPECT_EQ(info.FactsText(), u"Group · Abingdon, United Kingdom · 1991–present · alternative rock, art rock"_s);
}

TEST(RyTunesArtistInfoTest, ParsesTheDiscography) {
  const QList<ReleaseGroup> groups = ParseReleaseGroups(Object(kReleaseGroups));
  // The duplicate OK Computer and the broadcast are left out, the live album stays with its type.
  ASSERT_EQ(groups.count(), 4);
  EXPECT_EQ(groups[0].title, u"In Rainbows"_s);
  EXPECT_EQ(groups[0].year(), 2007);
  EXPECT_EQ(groups[1].secondary_types, QStringList() << u"Live"_s);
  EXPECT_EQ(groups[2].title, u"OK Computer"_s);
  EXPECT_EQ(groups[3].title, u"Creep"_s);  // Undated last.
  EXPECT_EQ(groups[2].CoverUrl(), QUrl(u"https://coverartarchive.org/release-group/rg-okc/front-250"_s));
}

TEST(RyTunesArtistInfoTest, ParsesTopRecordings) {
  const QList<TopRecording> recordings = ParseTopRecordings(QJsonDocument::fromJson(QByteArray(kTopRecordings)));
  ASSERT_EQ(recordings.count(), 2);  // The second Creep is a version of the first.
  EXPECT_EQ(recordings[0].title, u"Creep"_s);
  EXPECT_EQ(recordings[0].listen_count, 5000000);
  EXPECT_EQ(recordings[0].length_ms, 238000);
  EXPECT_EQ(recordings[0].CoverUrl(), QUrl(u"https://coverartarchive.org/release/rel1/123-250.jpg"_s));
  EXPECT_TRUE(recordings[1].CoverUrl().isEmpty());
}

TEST(RyTunesArtistInfoTest, ParsesWikidataAndWikipedia) {
  EXPECT_EQ(ParseWikidataEnwikiTitle(Object(kWikidata)), u"Radiohead"_s);
  Info info;
  ParseWikipediaSummary(Object(kSummary), &info);
  EXPECT_TRUE(info.bio.startsWith(u"Radiohead are an English rock band"_s));
  EXPECT_EQ(info.image, QUrl(u"https://upload.wikimedia.org/thumb/320px-Radiohead.jpg"_s));
  EXPECT_EQ(info.wikipedia, QUrl(u"https://en.wikipedia.org/wiki/Radiohead"_s));
}

TEST(RyTunesArtistInfoTest, RoundTripsThroughTheCache) {
  Info info;
  ParseArtist(Object(kArtist), &info);
  info.release_groups = ParseReleaseGroups(Object(kReleaseGroups));
  info.top_recordings = ParseTopRecordings(QJsonDocument::fromJson(QByteArray(kTopRecordings)));
  ParseWikipediaSummary(Object(kSummary), &info);
  info.fetched = 1765000000;
  const Info copy = FromJson(ToJson(info));
  EXPECT_TRUE(copy.valid);
  EXPECT_EQ(copy.mbid, info.mbid);
  EXPECT_EQ(copy.genres, info.genres);
  EXPECT_EQ(copy.bio, info.bio);
  EXPECT_EQ(copy.release_groups.count(), info.release_groups.count());
  EXPECT_EQ(copy.release_groups[1].secondary_types, info.release_groups[1].secondary_types);
  EXPECT_EQ(copy.top_recordings[0].caa_id, 123);
  EXPECT_EQ(copy.fetched, info.fetched);
}
