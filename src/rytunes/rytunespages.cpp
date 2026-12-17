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

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QButtonGroup>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QListWidgetItem>
#include <QHeaderView>
#include <QMenu>
#include <QAction>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QGraphicsDropShadowEffect>
#include <QDateTime>
#include <QRandomGenerator>
#include <QTimer>
#include <functional>
#include <QFrame>
#include <QHash>
#include <QDesktopServices>
#include <QRegularExpression>
#include <QCoreApplication>
#include <QResizeEvent>

#include "core/application.h"
#include "collection/collectionbackend.h"
#include "utilities/timeutils.h"

#include "rytunespages.h"
#include "rytuneslibrary.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

// Button text treats & as a shortcut marker, names like "Harbor & Ash" need it doubled.
QString ButtonText(QString text) { return text.replace(u'&', u"&&"_s); }

constexpr int kPagePadding = 44;
constexpr int kSectionsPerLoad = 12;
constexpr qint64 kRecentSeconds = 60LL * 60 * 24 * 90;

QScrollArea *ScrollPage(QWidget *content, QWidget *parent) {
  QScrollArea *area = new QScrollArea(parent);
  area->setObjectName(u"rtPageScroll"_s);
  area->setWidgetResizable(true);
  area->setFrameShape(QFrame::NoFrame);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidget(content);
  area->verticalScrollBar()->setSingleStep(24);
  return area;
}

QPushButton *FilterPill(const QString &text, QButtonGroup *group, QWidget *parent) {
  QPushButton *pill = Kit::Pill(text, parent);
  pill->setObjectName(u"rtFilterPill"_s);
  pill->setCheckable(true);
  group->addButton(pill);
  return pill;
}

QPixmap RoundedPixmap(const QPixmap &source, const int size, const qreal radius) {
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  QPainterPath path;
  path.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
  painter.setClipPath(path);
  painter.drawPixmap(QRect(0, 0, size, size), source);
  return pixmap;
}

SongList SongsOf(const QList<const Album*> &albums) {
  SongList songs;
  for (const Album *album : albums) songs << album->songs;
  return songs;
}

bool Matches(const Song &song, const QString &text) {
  if (text.isEmpty()) return true;
  return song.title().contains(text, Qt::CaseInsensitive) || song.artist().contains(text, Qt::CaseInsensitive) || song.album().contains(text, Qt::CaseInsensitive) || song.effective_albumartist().contains(text, Qt::CaseInsensitive);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// BrowsePage

BrowsePage::BrowsePage(BrowseHost *host, QWidget *parent) : QWidget(parent), host_(host), library_(host->library()) {
  setObjectName(u"rtBrowsePage"_s);
  setAttribute(Qt::WA_StyledBackground, true);
}

GradientColors BrowsePage::BackdropColors() const { return Backdrop::WarmColors(); }

// ---------------------------------------------------------------------------------------------------------------------
// AlbumSection

AlbumSection::AlbumSection(BrowseHost *host, const Album &album, const Style style, QWidget *parent)
    : QWidget(parent),
      key_(album.key),
      cover_(new QLabel(this)),
      cover_size_(style == Style::List ? 200 : 170),
      host_(host) {

  setObjectName(u"rtAlbumSection"_s);
  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 22, 0, 22);
  layout->setSpacing(32);

  cover_->setFixedSize(cover_size_, cover_size_);
  cover_->setCursor(Qt::PointingHandCursor);
  cover_->setPixmap(RoundedPixmap(host_->library()->Cover(key_, cover_size_ * 2), cover_size_, 4));
  QObject::connect(host_->library(), &Library::CoverLoaded, this, [this](const QString &key) {
    if (key == key_) cover_->setPixmap(RoundedPixmap(host_->library()->Cover(key_, cover_size_ * 2), cover_size_, 4));
  });
  QPushButton *cover_button = new QPushButton(this);
  cover_button->setObjectName(u"rtInvisibleButton"_s);
  cover_button->setFixedSize(cover_size_, cover_size_);
  cover_button->setCursor(Qt::PointingHandCursor);
  cover_button->setToolTip(tr("Open the album"));
  QObject::connect(cover_button, &QPushButton::clicked, this, [this]() { host_->ShowAlbum(key_); });
  QWidget *cover_holder = new QWidget(this);
  cover_holder->setFixedSize(cover_size_, cover_size_);
  cover_->setParent(cover_holder);
  cover_button->setParent(cover_holder);
  QVBoxLayout *left = new QVBoxLayout;
  left->addWidget(cover_holder);
  left->addStretch();
  layout->addLayout(left);

  QVBoxLayout *right = new QVBoxLayout;
  right->setSpacing(2);
  QHBoxLayout *title_row = new QHBoxLayout;
  title_row->setSpacing(8);
  QVBoxLayout *titles = new QVBoxLayout;
  titles->setSpacing(2);
  QPushButton *title = new QPushButton(ButtonText(album.title), this);
  title->setObjectName(u"rtLinkTitle"_s);
  title->setFont(Theme::Font(style == Style::List ? 24 : 20, style == Style::List ? QFont::ExtraBold : QFont::Bold));
  title->setCursor(Qt::PointingHandCursor);
  QObject::connect(title, &QPushButton::clicked, this, [this]() { host_->ShowAlbum(key_); });
  titles->addWidget(title, 0, Qt::AlignLeft);
  if (style == Style::List) {
    QPushButton *artist = new QPushButton(ButtonText(album.artist), this);
    artist->setObjectName(u"rtAccentLink"_s);
    artist->setFont(Theme::Font(15, QFont::DemiBold));
    artist->setCursor(Qt::PointingHandCursor);
    const QString artist_name = album.artist;
    QObject::connect(artist, &QPushButton::clicked, this, [this, artist_name]() { host_->ShowArtist(artist_name); });
    titles->addWidget(artist, 0, Qt::AlignLeft);
    QStringList meta;
    if (album.year > 0) meta << QString::number(album.year);
    meta << (album.songs.count() == 1 ? tr("1 song") : tr("%1 songs").arg(album.songs.count()));
    if (album.length_nanosec > 0) meta << tr("%1 min").arg(album.length_nanosec / 1000000000LL / 60);
    if (!album.FormatText().isEmpty()) meta << album.FormatText();
    titles->addWidget(Kit::Label(meta.join(u" · "_s), 12, QFont::Normal, u"rtTertiary"_s, this));
  }
  title_row->addLayout(titles, 1);
  if (style == Style::List) {
    QPushButton *play = Kit::Pill(tr("Play"), this, u"play"_s, true);
    QPushButton *shuffle = Kit::Pill(tr("Shuffle"), this);
    const SongList songs = album.songs;
    QObject::connect(play, &QPushButton::clicked, this, [this, songs]() { host_->PlaySongs(songs, 0, false); });
    QObject::connect(shuffle, &QPushButton::clicked, this, [this, songs]() { host_->PlaySongs(songs, 0, true); });
    title_row->addWidget(play, 0, Qt::AlignTop);
    title_row->addWidget(shuffle, 0, Qt::AlignTop);
  }
  else {
    title_row->addWidget(Kit::Label(album.year > 0 ? QString::number(album.year) : QString(), 13, QFont::Normal, u"rtTertiary"_s, this), 0, Qt::AlignTop | Qt::AlignRight);
  }
  right->addLayout(title_row);
  right->addSpacing(10);

  TrackTable *tracks = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Heart, TrackTableModel::Column::Time}, this);
  tracks->header()->hide();
  tracks->SetFitToContents(true);
  tracks->SetSongs(album.songs);
  tracks->SetPlaylistName(album.title);
  const SongList songs = album.songs;
  QObject::connect(tracks, &TrackTable::SongActivated, this, [this, songs](const int row) { host_->PlaySongs(songs, row, false); });
  right->addWidget(tracks);
  right->addStretch();
  layout->addLayout(right, 1);

}

// ---------------------------------------------------------------------------------------------------------------------
// AlbumsPage

AlbumsPage::AlbumsPage(BrowseHost *host, QWidget *parent)
    : BrowsePage(host, parent),
      filter_(Filter::All),
      sort_(Sort::Artist),
      list_mode_(false),
      count_(nullptr),
      sort_button_(nullptr),
      grid_button_(nullptr),
      list_button_(nullptr),
      stack_(new QStackedWidget(this)),
      grid_(new AlbumGrid(host, this)),
      list_area_(nullptr),
      list_layout_(nullptr),
      list_loaded_(0) {

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(kPagePadding, 4, kPagePadding - 12, 0);
  layout->setSpacing(0);

  // MY COLLECTION / Albums / counts, and the filters on the right.
  QHBoxLayout *header = new QHBoxLayout;
  QVBoxLayout *titles = new QVBoxLayout;
  titles->setSpacing(2);
  titles->addWidget(Kit::Overline(tr("My collection"), this));
  titles->addWidget(Kit::Label(tr("Albums"), 44, QFont::ExtraBold, u"rtPageTitle"_s, this));
  count_ = Kit::Label(QString(), 14, QFont::Normal, u"rtSecondary"_s, this);
  titles->addWidget(count_);
  header->addLayout(titles);
  header->addStretch();

  QButtonGroup *filters = new QButtonGroup(this);
  const QList<QPair<QString, Filter>> filter_list{{tr("All"), Filter::All}, {tr("Recently added"), Filter::Recent}, {tr("Lossless"), Filter::Lossless}, {tr("From YouTube"), Filter::YouTube}};
  for (const QPair<QString, Filter> &f : filter_list) {
    QPushButton *pill = FilterPill(f.first, filters, this);
    pill->setChecked(f.second == filter_);
    const Filter value = f.second;
    QObject::connect(pill, &QPushButton::clicked, this, [this, value]() { filter_ = value; Refresh(); });
    header->addWidget(pill, 0, Qt::AlignBottom);
  }
  sort_button_ = Kit::Pill(QString(), this);
  QMenu *sort_menu = new QMenu(sort_button_);
  const QList<QPair<QString, Sort>> sorts{{tr("Artist A–Z"), Sort::Artist}, {tr("Title A–Z"), Sort::Title}, {tr("Year, newest first"), Sort::Year}, {tr("Recently added"), Sort::Added}};
  for (const QPair<QString, Sort> &s : sorts) {
    const Sort value = s.second;
    sort_menu->addAction(s.first, this, [this, value]() { sort_ = value; UpdateSortText(); Refresh(); });
  }
  sort_button_->setMenu(sort_menu);
  UpdateSortText();
  header->addWidget(sort_button_, 0, Qt::AlignBottom);
  header->addSpacing(8);
  grid_button_ = Kit::CircleButton(u"grid"_s, tr("Grid"), 32, this);
  list_button_ = Kit::CircleButton(u"list"_s, tr("List"), 32, this);
  grid_button_->setCheckable(true);
  list_button_->setCheckable(true);
  QButtonGroup *modes = new QButtonGroup(this);
  modes->addButton(grid_button_);
  modes->addButton(list_button_);
  grid_button_->setChecked(true);
  QObject::connect(grid_button_, &QToolButton::clicked, this, [this]() { SetListMode(false); });
  QObject::connect(list_button_, &QToolButton::clicked, this, [this]() { SetListMode(true); });
  header->addWidget(grid_button_, 0, Qt::AlignBottom);
  header->addWidget(list_button_, 0, Qt::AlignBottom);
  header->addSpacing(12);
  layout->addLayout(header);
  layout->addSpacing(22);

  // Grid, or list sections loaded as they scroll into view.
  QWidget *list_content = new QWidget;
  list_content->setObjectName(u"rtBrowsePage"_s);
  list_layout_ = new QVBoxLayout(list_content);
  list_layout_->setContentsMargins(0, 0, 12, 0);
  list_layout_->setSpacing(0);
  list_layout_->addStretch();
  list_area_ = ScrollPage(list_content, this);
  QObject::connect(list_area_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](const int value) {
    if (value > list_area_->verticalScrollBar()->maximum() - 600) LoadMoreSections();
  });
  stack_->addWidget(grid_);
  stack_->addWidget(list_area_);
  layout->addWidget(stack_, 1);

  QObject::connect(library_, &Library::Changed, this, &AlbumsPage::Refresh);
  Refresh();

}

void AlbumsPage::UpdateSortText() {
  const QStringList names{tr("Artist A–Z"), tr("Title A–Z"), tr("Year"), tr("Recently added")};
  sort_button_->setText(tr("Sort: %1").arg(names.value(static_cast<int>(sort_))));
}

void AlbumsPage::SetFilter(const QString &text) {
  text_filter_ = text;
  Refresh();
}

QStringList AlbumsPage::FilteredKeys() const {

  const qint64 recent = QDateTime::currentSecsSinceEpoch() - kRecentSeconds;
  QList<const Album*> albums;
  for (const Album &album : library_->albums()) {
    switch (filter_) {
      case Filter::All: break;
      case Filter::Recent: if (album.added < recent) continue; break;
      case Filter::Lossless: if (!album.lossless) continue; break;
      case Filter::YouTube: if (!album.from_youtube) continue; break;
    }
    if (!text_filter_.isEmpty() && !album.title.contains(text_filter_, Qt::CaseInsensitive) && !album.artist.contains(text_filter_, Qt::CaseInsensitive)) continue;
    albums << &album;
  }
  switch (sort_) {
    case Sort::Artist: break;  // The library's order.
    case Sort::Title: std::stable_sort(albums.begin(), albums.end(), [](const Album *a, const Album *b) { return QString::localeAwareCompare(a->title, b->title) < 0; }); break;
    case Sort::Year: std::stable_sort(albums.begin(), albums.end(), [](const Album *a, const Album *b) { return a->year > b->year; }); break;
    case Sort::Added: std::stable_sort(albums.begin(), albums.end(), [](const Album *a, const Album *b) { return a->added > b->added; }); break;
  }
  QStringList keys;
  for (const Album *album : std::as_const(albums)) keys << album->key;
  return keys;

}

void AlbumsPage::Refresh() {

  const QStringList keys = FilteredKeys();
  int tracks = 0;
  qint64 length = 0;
  for (const QString &key : keys) {
    if (const Album *album = library_->album(key)) {
      tracks += static_cast<int>(album->songs.count());
      length += album->length_nanosec;
    }
  }
  count_->setText(Kit::CountText(static_cast<int>(keys.count()), tracks, length));
  grid_->SetAlbums(keys);

  // The list is rebuilt from the top.
  list_keys_ = keys;
  list_loaded_ = 0;
  while (list_layout_->count() > 1) {
    QLayoutItem *item = list_layout_->takeAt(0);
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }
  if (list_mode_) LoadMoreSections();

}

void AlbumsPage::LoadMoreSections() {

  if (!list_mode_) return;
  const int end = qMin(static_cast<int>(list_keys_.count()), list_loaded_ + kSectionsPerLoad);
  for (; list_loaded_ < end; ++list_loaded_) {
    const Album *album = library_->album(list_keys_[list_loaded_]);
    if (!album) continue;
    if (list_loaded_ > 0) {
      QFrame *line = new QFrame;
      line->setObjectName(u"rtSeparator"_s);
      line->setFixedHeight(1);
      list_layout_->insertWidget(list_layout_->count() - 1, line);
    }
    list_layout_->insertWidget(list_layout_->count() - 1, new AlbumSection(host_, *album, AlbumSection::Style::List));
  }

}

void AlbumsPage::SetListMode(const bool list) {
  list_mode_ = list;
  stack_->setCurrentWidget(list ? static_cast<QWidget*>(list_area_) : grid_);
  if (list && list_loaded_ == 0) LoadMoreSections();
}

// ---------------------------------------------------------------------------------------------------------------------
// AlbumPage

AlbumPage::AlbumPage(BrowseHost *host, QWidget *parent) : BrowsePage(host, parent) {

  QWidget *content = new QWidget;
  content->setObjectName(u"rtBrowsePage"_s);
  QVBoxLayout *layout = new QVBoxLayout(content);
  layout->setContentsMargins(kPagePadding, 4, kPagePadding, 32);
  layout->setSpacing(0);

  // Hero: cover with a shadow, ALBUM, title, meta line and buttons.
  QHBoxLayout *hero = new QHBoxLayout;
  hero->setSpacing(32);
  cover_ = new QLabel(content);
  cover_->setFixedSize(236, 236);
  QGraphicsDropShadowEffect *shadow = new QGraphicsDropShadowEffect(cover_);
  shadow->setBlurRadius(40);
  shadow->setOffset(0, 12);
  shadow->setColor(QColor(0, 0, 0, 160));
  cover_->setGraphicsEffect(shadow);
  hero->addWidget(cover_, 0, Qt::AlignTop);

  QVBoxLayout *info = new QVBoxLayout;
  info->setSpacing(6);
  info->addStretch();
  info->addWidget(Kit::Overline(tr("Album"), content));
  title_ = Kit::Label(QString(), 58, QFont::ExtraBold, u"rtHeroTitle"_s, content);
  title_->setWordWrap(true);
  info->addWidget(title_);
  QHBoxLayout *meta = new QHBoxLayout;
  meta->setSpacing(8);
  avatar_ = new QLabel(content);
  avatar_->setFixedSize(24, 24);
  artist_ = new QPushButton(content);
  artist_->setObjectName(u"rtWhiteLink"_s);
  artist_->setFont(Theme::Font(14, QFont::DemiBold));
  artist_->setCursor(Qt::PointingHandCursor);
  QObject::connect(artist_, &QPushButton::clicked, this, [this]() { if (const Album *album = library_->album(key_)) host_->ShowArtist(album->artist); });
  meta_ = Kit::Label(QString(), 14, QFont::Normal, u"rtSecondary"_s, content);
  badge_ = Kit::Label(QString(), 10, QFont::Bold, u"rtQualityBadge"_s, content);
  meta->addWidget(avatar_);
  meta->addWidget(artist_);
  meta->addWidget(meta_);
  meta->addWidget(badge_);
  meta->addStretch();
  info->addLayout(meta);
  info->addSpacing(14);

  QHBoxLayout *buttons = new QHBoxLayout;
  buttons->setSpacing(10);
  QPushButton *play = Kit::Pill(tr("Play"), content, u"play"_s, true);
  play->setObjectName(u"rtBigPill"_s);
  QPushButton *shuffle = Kit::Pill(tr("Shuffle"), content, u"shuffle"_s);
  shuffle->setObjectName(u"rtBigPill"_s);
  heart_ = Kit::CircleButton(u"heart"_s, tr("Favourite all the songs"), 44, content);
  QToolButton *more = Kit::CircleButton(u"more"_s, tr("More"), 44, content);
  QObject::connect(play, &QPushButton::clicked, this, [this]() { if (const Album *album = library_->album(key_)) host_->PlaySongs(album->songs, 0, false); });
  QObject::connect(shuffle, &QPushButton::clicked, this, [this]() { if (const Album *album = library_->album(key_)) host_->PlaySongs(album->songs, 0, true); });
  QObject::connect(heart_, &QToolButton::clicked, this, [this]() {
    const Album *album = library_->album(key_);
    if (!album) return;
    bool all_loved = true;
    QList<int> ids;
    for (const Song &song : album->songs) {
      all_loved = all_loved && song.rating() >= 0.99F;
      if (song.id() > 0) ids << song.id();
    }
    host_->app()->collection_backend()->UpdateSongsRatingAsync(ids, all_loved ? 0.0F : 1.0F);
  });
  QObject::connect(more, &QToolButton::clicked, this, [this, more]() {
    if (const Album *album = library_->album(key_)) SongActionsMenu(host_, album->songs, this, album->title)->popup(more->mapToGlobal(QPoint(0, more->height() + 4)));
  });
  buttons->addWidget(play);
  buttons->addWidget(shuffle);
  buttons->addWidget(heart_);
  buttons->addWidget(more);
  buttons->addStretch();
  info->addLayout(buttons);
  hero->addLayout(info, 1);
  layout->addLayout(hero);
  layout->addSpacing(28);

  tracks_ = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Artist, TrackTableModel::Column::Quality, TrackTableModel::Column::Heart, TrackTableModel::Column::Time}, content);
  tracks_->SetFitToContents(true);
  QObject::connect(tracks_, &TrackTable::SongActivated, this, [this](const int row) { if (const Album *album = library_->album(key_)) host_->PlaySongs(album->songs, row, false); });
  layout->addWidget(tracks_);
  layout->addStretch();

  QVBoxLayout *page_layout = new QVBoxLayout(this);
  page_layout->setContentsMargins(0, 0, 0, 0);
  page_layout->addWidget(ScrollPage(content, this));

  QObject::connect(library_, &Library::Changed, this, &AlbumPage::Refresh);
  QObject::connect(library_, &Library::CoverLoaded, this, [this](const QString &key) {
    if (key != key_) return;
    Refresh();
    Q_EMIT BackdropColorsChanged();
  });

}

GradientColors AlbumPage::BackdropColors() const {
  // The colours of the album's cover.
  return Backdrop::ColorsFromImage(library_->CoverImage(key_));
}

void AlbumPage::SetAlbum(const QString &key) {
  key_ = key;
  Refresh();
  Q_EMIT BackdropColorsChanged();
}

void AlbumPage::Refresh() {

  const Album *album = library_->album(key_);
  if (!album) {
    title_->setText(tr("This album is no longer in your collection"));
    tracks_->SetSongs(SongList());
    return;
  }
  cover_->setPixmap(RoundedPixmap(library_->Cover(key_, 472), 236, 4));
  title_->setText(album->title);
  title_->setFont(Theme::Font(album->title.length() > 24 ? 40 : 58, QFont::ExtraBold));
  avatar_->setPixmap(library_->ArtistImage(album->artist, 48).scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation));
  artist_->setText(ButtonText(album->artist));
  QStringList meta;
  if (album->year > 0) meta << QString::number(album->year);
  meta << tr("%1 (%2)").arg(album->songs.count() == 1 ? tr("1 track") : tr("%1 tracks").arg(album->songs.count()), tr("%1 min").arg(album->length_nanosec / 1000000000LL / 60));
  meta_->setText(u"·  "_s + meta.join(u"  ·  "_s));
  const Song &first = album->songs.first();
  QString badge = Kit::QualityText(first);
  if (first.bitrate() > 0 && !Library::IsLossless(first)) badge += u" · %1 KBPS"_s.arg(first.bitrate());
  badge_->setText(badge);
  badge_->setVisible(!badge.isEmpty());
  bool all_loved = !album->songs.isEmpty();
  for (const Song &song : album->songs) all_loved = all_loved && song.rating() >= 0.99F;
  heart_->setIcon(QIcon(Theme::IconPath(all_loved ? u"heart-filled-accent"_s : u"heart"_s)));
  tracks_->SetSongs(album->songs);
  tracks_->SetPlaylistName(album->title);

}

// ---------------------------------------------------------------------------------------------------------------------
// ArtistPage

namespace {

// For matching online titles with the collection: lower case letters and digits, without "(Remastered)" and the like.
QString MatchKey(QString text) {
  const qsizetype bracket = text.indexOf(QRegularExpression(u"\\s[\\(\\[]"_s));
  if (bracket > 0) text.truncate(bracket);
  QString key;
  for (const QChar c : text.toLower()) {
    if (c.isLetterOrNumber()) key += c;
  }
  return key;
}

// Empties a layout, with the widgets of its sub-layouts.
void ClearLayout(QLayout *layout) {
  while (QLayoutItem *item = layout->takeAt(0)) {
    if (QWidget *widget = item->widget()) widget->deleteLater();
    if (QLayout *child = item->layout()) ClearLayout(child);
    delete item;
  }
}

QString PlaysText(const qint64 count) {
  if (count >= 1000000) return QObject::tr("%1M plays").arg(QString::number(static_cast<double>(count) / 1000000.0, 'f', count >= 10000000 ? 0 : 1));
  if (count >= 1000) return QObject::tr("%1K plays").arg(QString::number(static_cast<double>(count) / 1000.0, 'f', count >= 10000 ? 0 : 1));
  return QObject::tr("%1 plays").arg(count);
}

QPixmap Round(const QPixmap &source, const int size) {
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  QPainterPath path;
  path.addEllipse(QRectF(0, 0, size, size));
  painter.setClipPath(path);
  // Centred square crop, photos are rarely square.
  const QPixmap scaled = source.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
  painter.drawPixmap((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
  return pixmap;
}

// A Song that carries only an image URL, to load images through the cover loader.
Song ImageSong(const QUrl &url, const QString &seed) {
  Song song;
  song.set_album(seed);
  song.set_art_automatic(url);
  return song;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// CardFlow

CardFlow::CardFlow(const int card_width, QWidget *parent) : QWidget(parent), card_width_(card_width) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void CardFlow::AddCard(QWidget *card) {
  card->setParent(this);
  card->setFixedWidth(card_width_);
  card->show();
  cards_ << card;
  updateGeometry();
}

int CardFlow::Layout(const int width, const bool apply) const {

  constexpr int kSpacing = 22;
  const int columns = qMax(1, (width + kSpacing) / (card_width_ + kSpacing));
  int y = 0;
  int row_height = 0;
  for (int i = 0; i < cards_.count(); ++i) {
    const int column = i % columns;
    if (column == 0 && i > 0) {
      y += row_height + kSpacing;
      row_height = 0;
    }
    const int height = cards_[i]->sizeHint().height();
    if (apply) cards_[i]->setGeometry(column * (card_width_ + kSpacing), y, card_width_, height);
    row_height = qMax(row_height, height);
  }
  return cards_.isEmpty() ? 0 : y + row_height;

}

int CardFlow::heightForWidth(const int width) const { return Layout(width, false); }

QSize CardFlow::sizeHint() const { return QSize(card_width_ * 4, Layout(qMax(width(), card_width_ * 4), false)); }

void CardFlow::resizeEvent(QResizeEvent *e) {
  QWidget::resizeEvent(e);
  const int height = Layout(width(), true);
  if (minimumHeight() != height) setMinimumHeight(height);
}

// ---------------------------------------------------------------------------------------------------------------------
// ArtistPage

ArtistPage::ArtistPage(BrowseHost *host, QWidget *parent) : BrowsePage(host, parent) {

  QWidget *content = new QWidget;
  content->setObjectName(u"rtBrowsePage"_s);
  QVBoxLayout *layout = new QVBoxLayout(content);
  layout->setContentsMargins(kPagePadding, 4, kPagePadding, 32);
  layout->setSpacing(0);

  // Hero: photo, ARTIST, name, facts, what's in the collection, buttons and links.
  QHBoxLayout *hero = new QHBoxLayout;
  hero->setSpacing(32);
  image_ = new QLabel(content);
  image_->setFixedSize(200, 200);
  hero->addWidget(image_, 0, Qt::AlignTop);
  QVBoxLayout *info = new QVBoxLayout;
  info->setSpacing(6);
  info->addStretch();
  info->addWidget(Kit::Overline(tr("Artist"), content));
  title_ = Kit::Label(QString(), 64, QFont::ExtraBold, u"rtHeroTitle"_s, content);
  title_->setWordWrap(true);
  info->addWidget(title_);
  facts_ = Kit::Label(QString(), 14, QFont::Normal, u"rtSecondary"_s, content);
  facts_->setWordWrap(true);
  info->addWidget(facts_);
  counts_ = Kit::Label(QString(), 13, QFont::Normal, u"rtTertiary"_s, content);
  info->addWidget(counts_);
  info->addSpacing(14);
  QHBoxLayout *buttons = new QHBoxLayout;
  buttons->setSpacing(10);
  QPushButton *play = Kit::Pill(tr("Play"), content, u"play"_s, true);
  play->setObjectName(u"rtBigPill"_s);
  QPushButton *shuffle = Kit::Pill(tr("Shuffle"), content, u"shuffle"_s);
  shuffle->setObjectName(u"rtBigPill"_s);
  QPushButton *albums_view = Kit::Pill(tr("All albums"), content);
  albums_view->setObjectName(u"rtBigPill"_s);
  albums_view->setToolTip(tr("Show the artist's albums in your collection with their tracks"));
  youtube_ = Kit::Pill(tr("YouTube Music"), content, u"search"_s);
  youtube_->setObjectName(u"rtBigPill"_s);
  youtube_->setToolTip(tr("Search the artist on YouTube Music"));
  QObject::connect(play, &QPushButton::clicked, this, [this]() { host_->PlaySongs(SongsOf(library_->AlbumsOfArtist(name_)), 0, false); });
  QObject::connect(shuffle, &QPushButton::clicked, this, [this]() { host_->PlaySongs(SongsOf(library_->AlbumsOfArtist(name_)), 0, true); });
  QObject::connect(albums_view, &QPushButton::clicked, this, [this]() { host_->ShowArtistInSplit(name_); });
  QObject::connect(youtube_, &QPushButton::clicked, this, [this]() { host_->SearchYouTubeMusic(name_); });
  buttons->addWidget(play);
  buttons->addWidget(shuffle);
  buttons->addWidget(albums_view);
  buttons->addWidget(youtube_);
  buttons->addStretch();
  info->addLayout(buttons);
  links_ = new QWidget(content);
  links_layout_ = new QHBoxLayout(links_);
  links_layout_->setContentsMargins(0, 8, 0, 0);
  links_layout_->setSpacing(14);
  info->addWidget(links_);
  hero->addLayout(info, 1);
  layout->addLayout(hero);
  layout->addSpacing(30);

  // Popular (3fr) and About (2fr).
  QHBoxLayout *columns = new QHBoxLayout;
  columns->setSpacing(36);
  QVBoxLayout *left = new QVBoxLayout;
  left->setSpacing(10);
  left->addWidget(Kit::Label(tr("Popular"), 18, QFont::Bold, u"rtSectionTitle"_s, content));
  popular_ = new QWidget(content);
  popular_layout_ = new QVBoxLayout(popular_);
  popular_layout_->setContentsMargins(0, 0, 0, 0);
  popular_layout_->setSpacing(0);
  left->addWidget(popular_);
  top_tracks_ = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Album, TrackTableModel::Column::Time}, content);
  top_tracks_->track_model()->SetNumberByPosition(true);
  top_tracks_->track_model()->SetShowThumbnails(true);
  top_tracks_->header()->hide();
  top_tracks_->SetFitToContents(true);
  QObject::connect(top_tracks_, &TrackTable::SongActivated, this, [this](const int row) { host_->PlaySongs(top_tracks_->track_model()->songs(), row, false); });
  left->addWidget(top_tracks_);
  left->addStretch();
  about_ = new QWidget(content);
  QVBoxLayout *right = new QVBoxLayout(about_);
  right->setContentsMargins(0, 0, 0, 0);
  right->setSpacing(10);
  right->addWidget(Kit::Label(tr("About"), 18, QFont::Bold, u"rtSectionTitle"_s, about_));
  bio_ = Kit::Label(QString(), 14, QFont::Normal, u"rtBio"_s, about_);
  bio_->setWordWrap(true);
  bio_->setTextFormat(Qt::RichText);
  bio_->setOpenExternalLinks(true);
  bio_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  right->addWidget(bio_);
  source_ = Kit::Label(QString(), 11, QFont::Normal, u"rtTertiary"_s, about_);
  source_->setWordWrap(true);
  right->addWidget(source_);
  right->addStretch();
  columns->addLayout(left, 3);
  columns->addWidget(about_, 2);
  layout->addLayout(columns);
  layout->addSpacing(34);

  // Discography
  discography_ = new QWidget(content);
  discography_layout_ = new QVBoxLayout(discography_);
  discography_layout_->setContentsMargins(0, 0, 0, 0);
  discography_layout_->setSpacing(12);
  layout->addWidget(discography_);
  albums_title_ = Kit::Label(tr("Albums in your collection"), 18, QFont::Bold, u"rtSectionTitle"_s, content);
  layout->addWidget(albums_title_);
  layout->addSpacing(10);
  albums_ = new AlbumGrid(host_, content);
  albums_->SetFitToContents(true);
  layout->addWidget(albums_);
  layout->addStretch();

  QVBoxLayout *page_layout = new QVBoxLayout(this);
  page_layout->setContentsMargins(0, 0, 0, 0);
  page_layout->addWidget(ScrollPage(content, this));

  QObject::connect(library_, &Library::Changed, this, &ArtistPage::Refresh);
  QObject::connect(library_, &Library::CoverLoaded, this, [this](const QString &key) {
    if (info_.image.isEmpty() || key == Library::SongCoverKey(ImageSong(info_.image, name_)) || !key.startsWith(u"song:"_s)) {
      image_->setPixmap(ArtistPhoto(200));
      Q_EMIT BackdropColorsChanged();
    }
  });
  ArtistInfoFetcher *fetcher = library_->artist_info();
  QObject::connect(fetcher, &ArtistInfoFetcher::Fetched, this, [this](const QString &name) { if (ArtistInfoFetcher::Key(name) == ArtistInfoFetcher::Key(name_)) ShowInfo(); });
  QObject::connect(fetcher, &ArtistInfoFetcher::FetchFailed, this, [this](const QString &name, const QString &error) {
    if (ArtistInfoFetcher::Key(name) != ArtistInfoFetcher::Key(name_)) return;
    source_->setText(tr("Couldn't get the artist info: %1").arg(error));
  });

}

QPixmap ArtistPage::ArtistPhoto(const int size) const {
  // The Wikipedia photo, or the newest album's cover until it's loaded and when there's none.
  if (!info_.image.isEmpty()) {
    const QImage photo = library_->SongCoverImage(ImageSong(info_.image, name_));
    if (!photo.isNull()) return Round(QPixmap::fromImage(photo), size);
  }
  return library_->ArtistImage(name_, size);
}

GradientColors ArtistPage::BackdropColors() const {
  // The colours of the artist's photo, or of the newest album.
  if (!info_.image.isEmpty()) {
    const QImage photo = library_->SongCoverImage(ImageSong(info_.image, name_));
    if (!photo.isNull()) return Backdrop::ColorsFromImage(photo);
  }
  const QList<const Album*> albums = library_->AlbumsOfArtist(name_);
  return albums.isEmpty() ? Backdrop::WarmColors() : Backdrop::ColorsFromImage(library_->CoverImage(albums.last()->key));
}

void ArtistPage::SetArtist(const QString &name) {

  name_ = name;
  Refresh();
  // The MusicBrainz ID from the tags saves a search.
  QString mbid;
  for (const Album *album : library_->AlbumsOfArtist(name_)) {
    for (const Song &song : album->songs) {
      if (!song.musicbrainz_album_artist_id().isEmpty()) mbid = song.musicbrainz_album_artist_id().section(u'/', 0, 0);
      else if (!song.musicbrainz_artist_id().isEmpty() && song.artist().compare(name_, Qt::CaseInsensitive) == 0) mbid = song.musicbrainz_artist_id().section(u'/', 0, 0);
      if (!mbid.isEmpty()) break;
    }
    if (!mbid.isEmpty()) break;
  }
  library_->artist_info()->Fetch(name_, mbid);
  ShowInfo();
  Q_EMIT BackdropColorsChanged();

}

void ArtistPage::Refresh() {

  const Artist *artist = library_->artist(name_);
  if (artist) name_ = artist->name;
  title_->setText(name_);
  title_->setFont(Theme::Font(name_.length() > 20 ? 44 : 64, QFont::ExtraBold));
  counts_->setText(artist ? tr("%1 in your collection").arg(Kit::CountText(static_cast<int>(artist->album_keys.count()), artist->track_count, -1)) : tr("Not in your collection"));
  youtube_->setVisible(host_->HasYouTubeMusic());
  ShowInfo();

}

void ArtistPage::ShowInfo() {

  info_ = library_->artist_info()->Cached(name_);
  const bool online = info_.valid;
  image_->setPixmap(ArtistPhoto(200));
  facts_->setText(online ? info_.FactsText() : QString());
  facts_->setVisible(online && !facts_->text().isEmpty());

  // Links: Wikipedia, the official site, MusicBrainz.
  ClearLayout(links_layout_);
  const QList<QPair<QString, QUrl>> links{{tr("Wikipedia"), info_.wikipedia}, {tr("Official site"), info_.homepage}, {u"MusicBrainz"_s, info_.MusicBrainzUrl()}};
  for (const QPair<QString, QUrl> &link : links) {
    if (!online || link.second.isEmpty()) continue;
    QLabel *label = Kit::Label(u"<a href=\"%1\" style=\"color:#A6A6AD; text-decoration:none;\">%2 ↗</a>"_s.arg(link.second.toString(QUrl::FullyEncoded), link.first.toHtmlEscaped()), 12, QFont::DemiBold, u"rtLink"_s, links_);
    label->setTextFormat(Qt::RichText);
    label->setOpenExternalLinks(true);
    links_layout_->addWidget(label);
  }
  links_layout_->addStretch();

  // About
  const bool enabled = ArtistInfoFetcher::IsEnabled();
  if (!info_.bio.isEmpty()) {
    QString bio = info_.bio;
    if (bio.length() > 900) bio = bio.left(bio.lastIndexOf(u' ', 900)) + u"…"_s;
    bio_->setText(bio.toHtmlEscaped() + (info_.wikipedia.isEmpty() ? QString() : u"<br><br><a href=\"%1\" style=\"color:#FF6B78; text-decoration:none;\">%2</a>"_s.arg(info_.wikipedia.toString(QUrl::FullyEncoded), tr("Read more on Wikipedia"))));
  }
  else if (online && !info_.disambiguation.isEmpty()) {
    bio_->setText(info_.disambiguation.toHtmlEscaped());
  }
  else {
    bio_->setText(QString());
  }
  bio_->setVisible(!bio_->text().isEmpty());
  if (!enabled) source_->setText(tr("Online artist info is off in Settings → ryTunes."));
  else if (library_->artist_info()->IsFetching(name_)) source_->setText(tr("Getting artist info…"));
  else if (online) source_->setText(tr("From MusicBrainz, ListenBrainz and Wikipedia."));
  else if (info_.fetched > 0) source_->setText(tr("MusicBrainz doesn't know this artist."));
  about_->setVisible(true);

  ShowPopular(info_);
  ShowDiscography(info_);

}

void ArtistPage::ShowPopular(const ArtistInfo::Info &info) {

  ClearLayout(popular_layout_);

  // The collection's songs by title, to play the ones you have.
  QHash<QString, Song> owned;
  const SongList songs = SongsOf(library_->AlbumsOfArtist(name_));
  for (const Song &song : songs) {
    const QString key = MatchKey(song.title());
    if (!owned.contains(key) || song.playcount() > owned[key].playcount()) owned.insert(key, song);
  }

  if (!info.top_recordings.isEmpty()) {
    top_tracks_->hide();
    popular_->show();
    for (int i = 0; i < qMin(10, static_cast<int>(info.top_recordings.count())); ++i) {
      const ArtistInfo::TopRecording &recording = info.top_recordings[i];
      popular_layout_->addWidget(PopularRow(i + 1, recording, owned.value(MatchKey(recording.title)), popular_));
    }
    return;
  }

  // Offline: the 5 most played songs of the collection, or the first 5 when nothing has been played.
  popular_->hide();
  top_tracks_->show();
  SongList sorted = songs;
  bool played = false;
  for (const Song &song : std::as_const(sorted)) played = played || song.playcount() > 0;
  if (played) std::stable_sort(sorted.begin(), sorted.end(), [](const Song &a, const Song &b) { return a.playcount() > b.playcount(); });
  top_tracks_->SetSongs(sorted.mid(0, 5));

}

QWidget *ArtistPage::PopularRow(const int number, const ArtistInfo::TopRecording &recording, const Song &owned, QWidget *parent) {

  // #, cover, title and album · plays, time, and Play (in the collection) or Find (on YouTube Music).
  QFrame *row = new QFrame(parent);
  row->setObjectName(u"rtPopularRow"_s);
  row->setFixedHeight(48);
  QHBoxLayout *layout = new QHBoxLayout(row);
  layout->setContentsMargins(10, 0, 8, 0);
  layout->setSpacing(12);
  QLabel *index = Kit::Label(QString::number(number), 12, QFont::Normal, u"rtTertiary"_s, row);
  index->setFixedWidth(18);
  layout->addWidget(index);
  QLabel *cover = new QLabel(row);
  cover->setFixedSize(32, 32);
  const bool is_owned = owned.is_valid();
  auto set_cover = [this, cover, recording, owned, is_owned]() {
    if (is_owned) cover->setPixmap(library_->Cover(Library::AlbumKey(owned), 64).scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else if (!recording.CoverUrl().isEmpty()) cover->setPixmap(library_->SongCover(ImageSong(recording.CoverUrl(), recording.release_name), 64).scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else cover->setPixmap(Library::Placeholder(recording.title, 32));
  };
  set_cover();
  QObject::connect(library_, &Library::CoverLoaded, cover, set_cover);
  layout->addWidget(cover);
  QVBoxLayout *text = new QVBoxLayout;
  text->setSpacing(1);
  QLabel *title = Kit::Label(recording.title, 13, QFont::DemiBold, u"rtSectionTitle"_s, row);
  title->setMinimumWidth(40);
  text->addWidget(title);
  QStringList meta;
  if (!recording.release_name.isEmpty()) meta << recording.release_name;
  if (recording.listen_count > 0) meta << PlaysText(recording.listen_count);
  QLabel *meta_label = Kit::Label(meta.join(u" · "_s), 11, QFont::Normal, u"rtSecondary"_s, row);
  meta_label->setMinimumWidth(40);
  text->addWidget(meta_label);
  layout->addLayout(text, 1);
  const qint64 length_ms = is_owned ? owned.length_nanosec() / 1000000 : recording.length_ms;
  if (length_ms > 0) layout->addWidget(Kit::Label(Utilities::PrettyTimeNanosec(length_ms * 1000000), 12, QFont::Normal, u"rtSecondary"_s, row));

  if (is_owned) {
    QPushButton *play = Kit::Pill(tr("Play"), row, u"play"_s);
    play->setToolTip(tr("In your collection"));
    QObject::connect(play, &QPushButton::clicked, this, [this, owned]() {
      // The album from this song on.
      if (const Album *album = library_->album(Library::AlbumKey(owned))) {
        for (int i = 0; i < album->songs.count(); ++i) {
          if (album->songs[i].url() == owned.url()) {
            host_->PlaySongs(album->songs, i, false);
            return;
          }
        }
      }
      host_->PlaySongs(SongList() << owned, 0, false);
    });
    layout->addWidget(play);
  }
  else if (host_->HasYouTubeMusic()) {
    QPushButton *find = Kit::Pill(tr("Find"), row, u"search"_s);
    find->setToolTip(tr("Not in your collection, search it on YouTube Music"));
    const QString query = name_ + u' ' + recording.title;
    QObject::connect(find, &QPushButton::clicked, this, [this, query]() { host_->SearchYouTubeMusic(query); });
    layout->addWidget(find);
  }
  return row;

}

void ArtistPage::ShowDiscography(const ArtistInfo::Info &info) {

  ClearLayout(discography_layout_);

  const QList<const Album*> collection_albums = library_->AlbumsOfArtist(name_);
  if (info.release_groups.isEmpty()) {
    // Offline: the collection's albums, newest first.
    discography_->hide();
    albums_title_->show();
    albums_->show();
    QStringList keys;
    for (const Album *album : collection_albums) keys.prepend(album->key);
    albums_->SetAlbums(keys);
    return;
  }
  albums_->hide();
  albums_title_->hide();
  discography_->show();

  QHash<QString, QString> owned;  // Title match key -> album key.
  for (const Album *album : collection_albums) owned.insert(MatchKey(album->title), album->key);

  // Albums, EPs, Singles, then live albums and compilations.
  const QList<QPair<QString, std::function<bool(const ArtistInfo::ReleaseGroup&)>>> sections{
    {tr("Albums"), [](const ArtistInfo::ReleaseGroup &g) { return g.type == "Album"_L1 && g.secondary_types.isEmpty(); }},
    {tr("EPs"), [](const ArtistInfo::ReleaseGroup &g) { return g.type == "EP"_L1 && g.secondary_types.isEmpty(); }},
    {tr("Singles"), [](const ArtistInfo::ReleaseGroup &g) { return g.type == "Single"_L1 && g.secondary_types.isEmpty(); }},
    {tr("Live, compilations and more"), [](const ArtistInfo::ReleaseGroup &g) { return !g.secondary_types.isEmpty(); }},
  };
  for (const auto &section : sections) {
    QList<ArtistInfo::ReleaseGroup> groups;
    for (const ArtistInfo::ReleaseGroup &group : info.release_groups) {
      if (section.second(group)) groups << group;
    }
    if (groups.isEmpty()) continue;
    QHBoxLayout *header = new QHBoxLayout;
    header->addWidget(Kit::Label(section.first, 18, QFont::Bold, u"rtSectionTitle"_s, discography_));
    header->addWidget(Kit::Label(QString::number(groups.count()), 13, QFont::Normal, u"rtTertiary"_s, discography_), 0, Qt::AlignBottom);
    header->addStretch();
    discography_layout_->addLayout(header);
    CardFlow *flow = new CardFlow(170, discography_);
    for (const ArtistInfo::ReleaseGroup &group : std::as_const(groups)) flow->AddCard(ReleaseCard(group, owned.value(MatchKey(group.title)), flow));
    discography_layout_->addWidget(flow);
    discography_layout_->addSpacing(18);
  }

}

QWidget *ArtistPage::ReleaseCard(const ArtistInfo::ReleaseGroup &group, const QString &owned_key, QWidget *parent) {

  // Cover, title, "2007 · Album", and "In library" for the albums you have.
  constexpr int kSize = 170;
  QWidget *card = new QWidget(parent);
  QVBoxLayout *layout = new QVBoxLayout(card);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(3);
  QPushButton *cover = new QPushButton(card);
  cover->setObjectName(u"rtInvisibleButton"_s);
  cover->setFixedSize(kSize, kSize);
  cover->setIconSize(QSize(kSize, kSize));
  cover->setCursor(Qt::PointingHandCursor);
  const Song cover_song = ImageSong(group.CoverUrl(250), group.title);
  auto set_cover = [this, cover, cover_song, owned_key]() {
    const QPixmap pixmap = owned_key.isEmpty() ? library_->SongCover(cover_song, kSize * 2) : library_->Cover(owned_key, kSize * 2);
    QPixmap rounded(kSize, kSize);
    rounded.fill(Qt::transparent);
    QPainter painter(&rounded);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, kSize, kSize), 4, 4);
    painter.setClipPath(path);
    painter.drawPixmap(QRect(0, 0, kSize, kSize), pixmap);
    painter.end();
    cover->setIcon(QIcon(rounded));
  };
  set_cover();
  QObject::connect(library_, &Library::CoverLoaded, cover, set_cover);
  layout->addWidget(cover);
  layout->addSpacing(6);
  QLabel *title = Kit::Label(QString(), 14, QFont::DemiBold, u"rtSectionTitle"_s, card);
  title->setText(QFontMetrics(title->font()).elidedText(group.title, Qt::ElideRight, kSize));
  title->setToolTip(group.title);
  layout->addWidget(title);
  QStringList meta;
  if (group.year() > 0) meta << QString::number(group.year());
  meta << (group.secondary_types.isEmpty() ? group.type : group.secondary_types.join(u", "_s));
  layout->addWidget(Kit::Label(meta.join(u" · "_s), 12, QFont::Normal, u"rtTertiary"_s, card));
  if (!owned_key.isEmpty()) {
    QLabel *badge = Kit::Label(tr("In library"), 10, QFont::Bold, u"rtInLibrary"_s, card);
    layout->addWidget(badge, 0, Qt::AlignLeft);
    cover->setToolTip(tr("Open the album"));
    QObject::connect(cover, &QPushButton::clicked, this, [this, owned_key]() { host_->ShowAlbum(owned_key); });
  }
  else if (host_->HasYouTubeMusic()) {
    cover->setToolTip(tr("Search it on YouTube Music"));
    const QString query = name_ + u' ' + group.title;
    QObject::connect(cover, &QPushButton::clicked, this, [this, query]() { host_->SearchYouTubeMusic(query); });
  }
  else {
    cover->setToolTip(tr("Open it on MusicBrainz"));
    const QUrl url(u"https://musicbrainz.org/release-group/"_s + group.mbid);
    QObject::connect(cover, &QPushButton::clicked, this, [url]() { QDesktopServices::openUrl(url); });
  }
  return card;

}

// ---------------------------------------------------------------------------------------------------------------------
// ArtistsPage

class ArtistListDelegate : public QStyledItemDelegate {
 public:
  ArtistListDelegate(Library *library, QObject *parent) : QStyledItemDelegate(parent), library_(library) {}
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const override {
    Q_UNUSED(idx)
    return QSize(option.rect.width(), 54);
  }
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const override {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const bool selected = option.state & QStyle::State_Selected;
    const bool hover = option.state & QStyle::State_MouseOver;
    if (selected || hover) {
      QPainterPath path;
      path.addRoundedRect(QRectF(option.rect).adjusted(0, 1, 0, -1), 8, 8);
      painter->fillPath(path, selected ? Theme::Color::kControl : Theme::Color::kInput);
    }
    const QString name = idx.data(Qt::UserRole).toString();
    const QRect avatar(option.rect.left() + 8, option.rect.center().y() - 20, 40, 40);
    if (name.isEmpty()) {
      painter->setPen(Qt::NoPen);
      painter->setBrush(Theme::Color::kControlActive);
      painter->drawEllipse(avatar);
      painter->drawPixmap(avatar.adjusted(11, 11, -11, -11), QIcon(Theme::IconPath(u"artists"_s)).pixmap(18, 18));
    }
    else {
      painter->drawPixmap(avatar, library_->ArtistImage(name, 80));
    }
    const QRect text(avatar.right() + 12, option.rect.top() + 8, option.rect.width() - 72, 20);
    QFont font = Theme::Font(14, selected ? QFont::DemiBold : QFont::Medium);
    painter->setFont(font);
    painter->setPen(Theme::Color::kTextPrimary);
    painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(idx.data().toString(), Qt::ElideRight, text.width()));
    painter->setFont(Theme::Font(12));
    painter->setPen(Theme::Color::kTextTertiary);
    painter->drawText(text.translated(0, 18), Qt::AlignLeft | Qt::AlignVCenter, idx.data(Qt::UserRole + 1).toString());
    painter->restore();
  }
 private:
  Library *library_;
};

ArtistsPage::ArtistsPage(BrowseHost *host, QWidget *parent) : BrowsePage(host, parent), sections_loaded_(0) {

  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  // Left: filter and artists.
  list_panel_ = new QWidget(this);
  list_panel_->setObjectName(u"rtArtistList"_s);
  list_panel_->setAttribute(Qt::WA_StyledBackground, true);
  list_panel_->setFixedWidth(270);
  QVBoxLayout *list_layout = new QVBoxLayout(list_panel_);
  list_layout->setContentsMargins(10, 14, 10, 10);
  list_layout->setSpacing(10);
  filter_ = new QLineEdit(list_panel_);
  filter_->setObjectName(u"rtSearch"_s);
  filter_->setPlaceholderText(tr("Filter artists"));
  filter_->setClearButtonEnabled(true);
  filter_->addAction(QIcon(Theme::IconPath(u"search"_s)), QLineEdit::LeadingPosition);
  QObject::connect(filter_, &QLineEdit::textChanged, this, &ArtistsPage::SetFilter);
  list_ = new QListWidget(list_panel_);
  list_->setObjectName(u"rtArtistListView"_s);
  list_->setItemDelegate(new ArtistListDelegate(library_, list_));
  list_->setMouseTracking(true);
  list_->setFrameShape(QFrame::NoFrame);
  list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  QObject::connect(list_, &QListWidget::currentItemChanged, this, &ArtistsPage::ShowSelected);
  QObject::connect(library_, &Library::CoverLoaded, list_->viewport(), qOverload<>(&QWidget::update));
  list_layout->addWidget(filter_);
  list_layout->addWidget(list_, 1);
  layout->addWidget(list_panel_);

  // Right: sticky header and the albums.
  QWidget *right = new QWidget(this);
  QVBoxLayout *right_layout = new QVBoxLayout(right);
  right_layout->setContentsMargins(28, 10, 28, 0);
  right_layout->setSpacing(0);
  QHBoxLayout *header = new QHBoxLayout;
  header->setSpacing(10);
  QToolButton *pane = Kit::CircleButton(u"pane"_s, tr("Show or hide the artist list"), 32, right);
  QObject::connect(pane, &QToolButton::clicked, this, [this]() { list_panel_->setVisible(!list_panel_->isVisible()); });
  header->addWidget(pane, 0, Qt::AlignTop);
  QVBoxLayout *titles = new QVBoxLayout;
  titles->setSpacing(0);
  title_ = Kit::Label(QString(), 28, QFont::ExtraBold, u"rtPageTitle"_s, right);
  counts_ = Kit::Label(QString(), 12, QFont::Normal, u"rtSecondary"_s, right);
  titles->addWidget(title_);
  titles->addWidget(counts_);
  header->addLayout(titles, 1);
  QPushButton *play = Kit::Pill(tr("Play"), right, u"play"_s, true);
  QPushButton *shuffle = Kit::Pill(tr("Shuffle"), right, u"shuffle"_s);
  artist_page_ = Kit::Pill(tr("Artist page"), right);
  QObject::connect(play, &QPushButton::clicked, this, [this]() { host_->PlaySongs(CurrentSongs(), 0, false); });
  QObject::connect(shuffle, &QPushButton::clicked, this, [this]() { host_->PlaySongs(CurrentSongs(), 0, true); });
  QObject::connect(artist_page_, &QPushButton::clicked, this, [this]() { if (!current_.isEmpty()) host_->ShowArtist(current_); });
  header->addWidget(play, 0, Qt::AlignTop);
  header->addWidget(shuffle, 0, Qt::AlignTop);
  header->addWidget(artist_page_, 0, Qt::AlignTop);
  right_layout->addLayout(header);
  right_layout->addSpacing(12);
  QFrame *line = new QFrame(right);
  line->setObjectName(u"rtSeparator"_s);
  line->setFixedHeight(1);
  right_layout->addWidget(line);

  QWidget *content = new QWidget;
  content->setObjectName(u"rtBrowsePage"_s);
  sections_layout_ = new QVBoxLayout(content);
  sections_layout_->setContentsMargins(0, 0, 0, 0);
  sections_layout_->setSpacing(0);
  sections_layout_->addStretch();
  area_ = ScrollPage(content, right);
  QObject::connect(area_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](const int value) {
    if (value > area_->verticalScrollBar()->maximum() - 600) LoadMoreSections();
  });
  right_layout->addWidget(area_, 1);
  layout->addWidget(right, 1);

  QObject::connect(library_, &Library::Changed, this, &ArtistsPage::Refresh);
  Refresh();

}

void ArtistsPage::Refresh() {

  const QString selected = current_;
  const QSignalBlocker blocker(list_);
  list_->clear();
  QListWidgetItem *all = new QListWidgetItem(tr("All artists"), list_);
  all->setData(Qt::UserRole, QString());
  all->setData(Qt::UserRole + 1, tr("%1 artists").arg(library_->artists().count()));
  QListWidgetItem *current_item = all;
  for (const Artist &artist : library_->artists()) {
    QListWidgetItem *item = new QListWidgetItem(artist.name, list_);
    item->setData(Qt::UserRole, artist.name);
    item->setData(Qt::UserRole + 1, artist.album_keys.count() == 1 ? tr("1 album") : tr("%1 albums").arg(artist.album_keys.count()));
    if (artist.name.compare(selected, Qt::CaseInsensitive) == 0) current_item = item;
  }
  list_->setCurrentItem(current_item);
  SetFilter(filter_->text());
  ShowSelected();

}

void ArtistsPage::SetFilter(const QString &text) {
  if (filter_->text() != text) filter_->setText(text);
  for (int i = 1; i < list_->count(); ++i) {
    QListWidgetItem *item = list_->item(i);
    item->setHidden(!text.isEmpty() && !item->text().contains(text, Qt::CaseInsensitive));
  }
}

void ArtistsPage::SelectArtist(const QString &name) {
  for (int i = 0; i < list_->count(); ++i) {
    if (list_->item(i)->data(Qt::UserRole).toString().compare(name, Qt::CaseInsensitive) == 0) {
      list_->setCurrentRow(i);
      list_->scrollToItem(list_->item(i));
      return;
    }
  }
}

SongList ArtistsPage::CurrentSongs() const {
  if (current_.isEmpty()) return library_->songs();
  return SongsOf(library_->AlbumsOfArtist(current_));
}

void ArtistsPage::ShowSelected() {

  QListWidgetItem *item = list_->currentItem();
  current_ = item ? item->data(Qt::UserRole).toString() : QString();
  artist_page_->setVisible(!current_.isEmpty());

  QList<const Album*> albums;
  if (current_.isEmpty()) {
    for (const Album &album : library_->albums()) albums << &album;
    title_->setText(tr("All artists"));
  }
  else {
    albums = library_->AlbumsOfArtist(current_);
    title_->setText(current_);
  }
  int tracks = 0;
  qint64 length = 0;
  section_keys_.clear();
  for (const Album *album : std::as_const(albums)) {
    tracks += static_cast<int>(album->songs.count());
    length += album->length_nanosec;
    section_keys_ << album->key;
  }
  counts_->setText(Kit::CountText(static_cast<int>(albums.count()), tracks, length));

  while (sections_layout_->count() > 1) {
    QLayoutItem *layout_item = sections_layout_->takeAt(0);
    if (layout_item->widget()) layout_item->widget()->deleteLater();
    delete layout_item;
  }
  sections_loaded_ = 0;
  area_->verticalScrollBar()->setValue(0);
  LoadMoreSections();

}

void ArtistsPage::LoadMoreSections() {

  const int end = qMin(static_cast<int>(section_keys_.count()), sections_loaded_ + kSectionsPerLoad);
  for (; sections_loaded_ < end; ++sections_loaded_) {
    const Album *album = library_->album(section_keys_[sections_loaded_]);
    if (!album) continue;
    if (sections_loaded_ > 0) {
      QFrame *line = new QFrame;
      line->setObjectName(u"rtSeparator"_s);
      line->setFixedHeight(1);
      sections_layout_->insertWidget(sections_layout_->count() - 1, line);
    }
    sections_layout_->insertWidget(sections_layout_->count() - 1, new AlbumSection(host_, *album, AlbumSection::Style::Artist));
  }

}

// ---------------------------------------------------------------------------------------------------------------------
// LetterRail

LetterRail::LetterRail(QWidget *parent) : QWidget(parent) {
  setFixedWidth(18);
  setCursor(Qt::PointingHandCursor);
}

QString LetterRail::Letters() { return u"#ABCDEFGHIJKLMNOPQRSTUVWXYZ"_s; }

void LetterRail::SetActiveLetters(const QSet<QChar> &letters) {
  active_ = letters;
  update();
}

QSize LetterRail::sizeHint() const { return QSize(18, static_cast<int>(Letters().length()) * 13); }

QChar LetterRail::LetterAt(const int y) const {
  const QString letters = Letters();
  const int step = 13;
  const int top = qMax(0, (height() - static_cast<int>(letters.length()) * step) / 2);
  const int index = (y - top) / step;
  return index >= 0 && index < letters.length() ? letters.at(index) : QChar();
}

void LetterRail::paintEvent(QPaintEvent *e) {
  Q_UNUSED(e)
  QPainter painter(this);
  const QString letters = Letters();
  const int step = 13;
  const int top = qMax(0, (height() - static_cast<int>(letters.length()) * step) / 2);
  painter.setFont(Theme::Font(10, QFont::Bold));
  for (int i = 0; i < letters.length(); ++i) {
    painter.setPen(active_.contains(letters.at(i)) ? Theme::Color::kTextPrimary : Theme::Color::kTextInactive);
    painter.drawText(QRect(0, top + i * step, width(), step), Qt::AlignCenter, letters.at(i));
  }
}

void LetterRail::mousePressEvent(QMouseEvent *e) {
  const QChar letter = LetterAt(e->pos().y());
  if (!letter.isNull()) Q_EMIT LetterClicked(letter);
}

// ---------------------------------------------------------------------------------------------------------------------
// TracksPage

TracksPage::TracksPage(BrowseHost *host, QWidget *parent) : BrowsePage(host, parent), filter_(Filter::Songs), group_(Group::None) {

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(kPagePadding - 16, 4, 8, 0);
  layout->setSpacing(10);

  // Controls row.
  QHBoxLayout *controls = new QHBoxLayout;
  controls->setContentsMargins(16, 0, 0, 0);
  controls->setSpacing(8);
  filter_edit_ = new QLineEdit(this);
  filter_edit_->setObjectName(u"rtSearch"_s);
  filter_edit_->setPlaceholderText(tr("Filter collection"));
  filter_edit_->setClearButtonEnabled(true);
  filter_edit_->setFixedWidth(220);
  filter_edit_->addAction(QIcon(Theme::IconPath(u"filter"_s)), QLineEdit::LeadingPosition);
  QObject::connect(filter_edit_, &QLineEdit::textChanged, this, &TracksPage::Refresh);
  controls->addWidget(filter_edit_);
  QButtonGroup *filters = new QButtonGroup(this);
  const QList<QPair<QString, Filter>> filter_list{{tr("Songs"), Filter::Songs}, {tr("Recently added"), Filter::Recent}, {tr("From YouTube"), Filter::YouTube}};
  for (const QPair<QString, Filter> &f : filter_list) {
    QPushButton *pill = FilterPill(f.first, filters, this);
    pill->setChecked(f.second == filter_);
    const Filter value = f.second;
    QObject::connect(pill, &QPushButton::clicked, this, [this, value]() { filter_ = value; Refresh(); });
    controls->addWidget(pill);
  }
  group_button_ = Kit::Pill(QString(), this);
  QMenu *group_menu = new QMenu(group_button_);
  const QList<QPair<QString, Group>> groups{{tr("None"), Group::None}, {tr("Artist"), Group::Artist}, {tr("Album"), Group::Album}, {tr("Year"), Group::Year}, {tr("Title"), Group::Title}};
  for (const QPair<QString, Group> &g : groups) {
    const Group value = g.second;
    group_menu->addAction(g.first, this, [this, value]() { group_ = value; UpdateGroupText(); Refresh(); });
  }
  group_button_->setMenu(group_menu);
  UpdateGroupText();
  controls->addWidget(group_button_);
  QPushButton *shuffle_all = Kit::Pill(tr("Shuffle all"), this);
  QObject::connect(shuffle_all, &QPushButton::clicked, this, [this]() { host_->PlaySongs(table_->track_model()->songs(), 0, true); });
  controls->addWidget(shuffle_all);
  QPushButton *columns_button = Kit::Pill(tr("Columns"), this, u"columns"_s);
  controls->addWidget(columns_button);
  controls->addStretch();
  layout->addLayout(controls);

  count_ = Kit::Label(QString(), 12, QFont::Normal, u"rtTertiary"_s, this);
  count_->setContentsMargins(16, 0, 0, 0);
  layout->addWidget(count_);

  QHBoxLayout *body = new QHBoxLayout;
  body->setSpacing(6);
  table_ = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Artist, TrackTableModel::Column::Album, TrackTableModel::Column::Year, TrackTableModel::Column::Quality, TrackTableModel::Column::Time}, this);
  table_->track_model()->SetNumberByPosition(false);
  table_->track_model()->SetShowThumbnails(true);
  table_->header()->hide();  // Ryan's preferred header-less variant (08b).
  table_->SetPlaylistName(tr("Tracks"));
  QObject::connect(table_, &TrackTable::SongActivated, this, [this](const int row) { host_->PlaySongs(table_->track_model()->songs(), row, false); });
  body->addWidget(table_, 1);
  rail_ = new LetterRail(this);
  QObject::connect(rail_, &LetterRail::LetterClicked, table_, &TrackTable::ScrollToLetter);
  body->addWidget(rail_);
  layout->addLayout(body, 1);

  // Columns: a checklist, Title can't be hidden.
  QMenu *columns_menu = new QMenu(columns_button);
  columns_menu->addSection(tr("Show columns"));
  const QList<QPair<QString, TrackTableModel::Column>> optional_columns{{tr("Artist"), TrackTableModel::Column::Artist}, {tr("Album"), TrackTableModel::Column::Album}, {tr("Year"), TrackTableModel::Column::Year}, {tr("Quality"), TrackTableModel::Column::Quality}, {tr("Time"), TrackTableModel::Column::Time}};
  QList<QAction*> column_actions;
  for (const QPair<QString, TrackTableModel::Column> &c : optional_columns) {
    QAction *action = columns_menu->addAction(c.first);
    action->setCheckable(true);
    action->setChecked(true);
    const int section = static_cast<int>(table_->track_model()->columns().indexOf(c.second));
    QObject::connect(action, &QAction::toggled, this, [this, section](const bool on) { table_->setColumnHidden(section, !on); table_->resize(table_->size()); QResizeEvent ev(table_->size(), table_->size()); QCoreApplication::sendEvent(table_, &ev); });
    column_actions << action;
  }
  columns_menu->addSeparator();
  columns_menu->addAction(tr("Show all columns"), this, [column_actions]() { for (QAction *action : column_actions) action->setChecked(true); });
  columns_button->setMenu(columns_menu);

  QObject::connect(library_, &Library::Changed, this, &TracksPage::Refresh);
  Refresh();

}

void TracksPage::UpdateGroupText() {
  const QStringList names{tr("None"), tr("Artist"), tr("Album"), tr("Year"), tr("Title")};
  group_button_->setText(tr("Group by: %1").arg(names.value(static_cast<int>(group_))));
}

void TracksPage::SetFilter(const QString &text) {
  if (filter_edit_->text() != text) filter_edit_->setText(text);
}

void TracksPage::Refresh() {

  const QString text = filter_edit_->text().trimmed();
  const qint64 recent = QDateTime::currentSecsSinceEpoch() - kRecentSeconds;
  SongList songs;
  // The library's albums are in artist / year / album order, with the tracks in order.
  for (const Album &album : library_->albums()) {
    for (const Song &song : album.songs) {
      if (filter_ == Filter::Recent && song.ctime() < recent) continue;
      if (filter_ == Filter::YouTube && !Library::IsFromYouTube(song)) continue;
      if (!Matches(song, text)) continue;
      songs << song;
    }
  }
  switch (group_) {
    case Group::None: break;
    case Group::Artist: std::stable_sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return QString::localeAwareCompare(a.artist(), b.artist()) < 0; }); break;
    case Group::Album: std::stable_sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return QString::localeAwareCompare(a.album(), b.album()) < 0; }); break;
    case Group::Year: std::stable_sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return a.year() > b.year(); }); break;
    case Group::Title: std::stable_sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return QString::localeAwareCompare(a.title(), b.title()) < 0; }); break;
  }
  if (filter_ == Filter::Recent) std::stable_sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return a.ctime() > b.ctime(); });

  qint64 length = 0;
  QSet<QChar> letters;
  for (const Song &song : std::as_const(songs)) {
    length += qMax(0LL, song.length_nanosec());
    const QString name = song.effective_albumartist();
    letters << (name.isEmpty() || !name.at(0).isLetter() ? u'#' : name.at(0).toUpper());
  }
  table_->SetSongs(songs);
  rail_->SetActiveLetters(letters);
  // "55 tracks · 3:30:16"
  QString count = songs.count() == 1 ? tr("1 track") : tr("%1 tracks").arg(songs.count());
  if (length > 0) count += u" · "_s + Utilities::PrettyTimeNanosec(length);
  count_->setText(count);

}

}  // namespace RyTunes
