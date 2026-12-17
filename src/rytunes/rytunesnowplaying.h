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

#ifndef RYTUNESNOWPLAYING_H
#define RYTUNESNOWPLAYING_H

#include <QList>
#include <QString>
#include <QTimer>

#include "core/song.h"
#include "utilities/lrcutils.h"
#include "lyrics/lyricssearchresult.h"
#include "covermanager/albumcoverloaderresult.h"
#include "rytunespages.h"

class QLabel;
class QPushButton;
class QStackedWidget;
class QScrollArea;
class QVBoxLayout;
class QGridLayout;
class LyricsFetcher;

namespace RyTunes {

// Now Playing (screen 07): the cover, title, artist · album and file details on the left,
// and Lyrics · Up next · Album · Artist info on the right. Synced lyrics follow the song and a click on a line seeks to it.
class NowPlayingPage : public BrowsePage {
  Q_OBJECT

 public:
  enum class Tab { Lyrics, UpNext, Album, ArtistInfo };
  explicit NowPlayingPage(BrowseHost *host, QWidget *parent = nullptr);
  void ShowTab(const Tab tab);
  GradientColors BackdropColors() const override { return colors_; }

 protected:
  bool eventFilter(QObject *object, QEvent *event) override;
  void showEvent(QShowEvent *e) override;

 private Q_SLOTS:
  void SongChanged(const Song &song);
  void CoverLoaded(const Song &song, const AlbumCoverLoaderResult &result);
  void LyricsFetched(const quint64 id, const LyricsSearchResult &result);
  void UpdateLyricsLine();
  void UpdateUpNext();

 private:
  void SetLyrics(const QString &lyrics, const QString &synced_lyrics, const QString &source);
  void ClearLyrics(const QString &message);
  void UpdateDetails();
  void UpdateAlbumTab();

 private:
  Song song_;
  GradientColors colors_;
  QLabel *cover_;
  QLabel *title_;
  QPushButton *artist_;
  QPushButton *album_;
  QGridLayout *details_;
  QList<QPushButton*> tabs_;
  QStackedWidget *stack_;

  // Lyrics
  QScrollArea *lyrics_area_;
  QVBoxLayout *lyrics_layout_;
  QList<QLabel*> lyrics_labels_;
  Utilities::LRCLines synced_lines_;
  int current_line_;
  QLabel *lyrics_footnote_;
  LyricsFetcher *fetcher_;
  quint64 fetch_id_;
  QTimer line_timer_;

  TrackTable *up_next_;
  TrackTable *album_tracks_;
  QLabel *album_title_;
  AlbumGrid *artist_albums_;
  QLabel *artist_title_;
};

}  // namespace RyTunes

#endif  // RYTUNESNOWPLAYING_H
