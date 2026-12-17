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

#ifndef RYTUNESPAGES_H
#define RYTUNESPAGES_H

#include <QWidget>
#include <QList>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QStyledItemDelegate>

#include "core/song.h"
#include "rytunesbrowse.h"
#include "rytunesbackdrop.h"
#include "rytunesartistinfo.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QButtonGroup;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;
class QListWidget;
class QListWidgetItem;

namespace RyTunes {

class Library;
struct Album;

// Base of the browse pages. The top bar search goes to SetFilter() on pages that filter.
class BrowsePage : public QWidget {
  Q_OBJECT

 public:
  explicit BrowsePage(BrowseHost *host, QWidget *parent = nullptr);
  virtual bool can_filter() const { return false; }
  virtual void SetFilter(const QString &text) { Q_UNUSED(text) }
  Library *library() const { return library_; }
  // The colours of the backdrop glow on this page: warm, or taken from the cover on album, artist and Now Playing pages.
  virtual GradientColors BackdropColors() const;

 Q_SIGNALS:
  void BackdropColorsChanged();

 protected:
  BrowseHost *host_;
  Library *library_;
};

// One album as a section: cover on the left, title, accent artist, meta, Play / Shuffle and the tracks (screen 02).
class AlbumSection : public QWidget {
  Q_OBJECT

 public:
  enum class Style { List, Artist };
  explicit AlbumSection(BrowseHost *host, const Album &album, const Style style, QWidget *parent = nullptr);

 private:
  QString key_;
  QLabel *cover_;
  int cover_size_;
  BrowseHost *host_;
};

// Albums: grid (screen 01) or iTunes-style list (screen 02), with filters and sort.
class AlbumsPage : public BrowsePage {
  Q_OBJECT

 public:
  explicit AlbumsPage(BrowseHost *host, QWidget *parent = nullptr);
  bool can_filter() const override { return true; }
  void SetFilter(const QString &text) override;

 private Q_SLOTS:
  void Refresh();
  void LoadMoreSections();

 private:
  enum class Filter { All, Recent, Lossless, YouTube };
  enum class Sort { Artist, Title, Year, Added };
  QStringList FilteredKeys() const;
  void SetListMode(const bool list);
  void UpdateSortText();

 private:
  Filter filter_;
  Sort sort_;
  QString text_filter_;
  bool list_mode_;
  QLabel *count_;
  QPushButton *sort_button_;
  QToolButton *grid_button_;
  QToolButton *list_button_;
  QStackedWidget *stack_;
  AlbumGrid *grid_;
  QScrollArea *list_area_;
  QVBoxLayout *list_layout_;
  QStringList list_keys_;
  int list_loaded_;
};

// One album (screen 03).
class AlbumPage : public BrowsePage {
  Q_OBJECT

 public:
  explicit AlbumPage(BrowseHost *host, QWidget *parent = nullptr);
  void SetAlbum(const QString &key);
  QString key() const { return key_; }
  GradientColors BackdropColors() const override;

 private Q_SLOTS:
  void Refresh();

 private:
  QString key_;
  QLabel *cover_;
  QLabel *title_;
  QLabel *avatar_;
  QPushButton *artist_;
  QLabel *meta_;
  QLabel *badge_;
  QToolButton *heart_;
  TrackTable *tracks_;
};

// One artist (screen 04).
class ArtistPage : public BrowsePage {
  Q_OBJECT

 public:
  explicit ArtistPage(BrowseHost *host, QWidget *parent = nullptr);
  void SetArtist(const QString &name);
  QString name() const { return name_; }
  GradientColors BackdropColors() const override;

 private Q_SLOTS:
  void Refresh();

 private:
  void ShowInfo();
  void ShowPopular(const ArtistInfo::Info &info);
  void ShowDiscography(const ArtistInfo::Info &info);
  QWidget *PopularRow(const int number, const ArtistInfo::TopRecording &recording, const Song &owned, QWidget *parent);
  QWidget *ReleaseCard(const ArtistInfo::ReleaseGroup &group, const QString &owned_key, QWidget *parent);
  QPixmap ArtistPhoto(const int size) const;

  QString name_;
  ArtistInfo::Info info_;
  QLabel *image_;
  QLabel *title_;
  QLabel *facts_;
  QLabel *counts_;
  QWidget *links_;
  QHBoxLayout *links_layout_;
  QPushButton *youtube_;
  // Popular: the online top songs, or the most played songs of the collection.
  QWidget *popular_;
  QVBoxLayout *popular_layout_;
  TrackTable *top_tracks_;
  // About
  QWidget *about_;
  QLabel *bio_;
  QLabel *source_;
  // Discography: online sections, or the collection's albums.
  QWidget *discography_;
  QVBoxLayout *discography_layout_;
  QLabel *albums_title_;
  AlbumGrid *albums_;
};

// Cards in rows that wrap to the width, for the discography.
class CardFlow : public QWidget {
  Q_OBJECT

 public:
  explicit CardFlow(const int card_width, QWidget *parent = nullptr);
  void AddCard(QWidget *card);
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(const int width) const override;
  QSize sizeHint() const override;

 protected:
  void resizeEvent(QResizeEvent *e) override;

 private:
  int Layout(const int width, const bool apply) const;
  int card_width_;
  QList<QWidget*> cards_;
};

// The artist list next to the artist's albums (screen 05).
class ArtistsPage : public BrowsePage {
  Q_OBJECT

 public:
  explicit ArtistsPage(BrowseHost *host, QWidget *parent = nullptr);
  bool can_filter() const override { return true; }
  void SetFilter(const QString &text) override;
  void SelectArtist(const QString &name);
  QString current_artist() const { return current_; }

 private Q_SLOTS:
  void Refresh();
  void ShowSelected();
  void LoadMoreSections();

 private:
  SongList CurrentSongs() const;

 private:
  QString current_;  // Empty for all artists.
  QWidget *list_panel_;
  QLineEdit *filter_;
  QListWidget *list_;
  QLabel *title_;
  QLabel *counts_;
  QPushButton *artist_page_;
  QScrollArea *area_;
  QVBoxLayout *sections_layout_;
  QStringList section_keys_;
  int sections_loaded_;
};

// The A–Z rail on the right of the tracks list.
class LetterRail : public QWidget {
  Q_OBJECT

 public:
  explicit LetterRail(QWidget *parent = nullptr);
  void SetActiveLetters(const QSet<QChar> &letters);
  QSize sizeHint() const override;

 Q_SIGNALS:
  void LetterClicked(const QChar letter);

 protected:
  void paintEvent(QPaintEvent *e) override;
  void mousePressEvent(QMouseEvent *e) override;

 private:
  QChar LetterAt(const int y) const;
  static QString Letters();
  QSet<QChar> active_;
};

// All tracks without a header (screen 08b).
class TracksPage : public BrowsePage {
  Q_OBJECT

 public:
  explicit TracksPage(BrowseHost *host, QWidget *parent = nullptr);
  bool can_filter() const override { return true; }
  void SetFilter(const QString &text) override;

 private Q_SLOTS:
  void Refresh();

 private:
  enum class Filter { Songs, Recent, YouTube };
  enum class Group { None, Artist, Album, Year, Title };
  void UpdateGroupText();

 private:
  Filter filter_;
  Group group_;
  QLineEdit *filter_edit_;
  QPushButton *group_button_;
  QLabel *count_;
  TrackTable *table_;
  LetterRail *rail_;
};

}  // namespace RyTunes

#endif  // RYTUNESPAGES_H
