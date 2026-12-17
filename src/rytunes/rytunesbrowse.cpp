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

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QHeaderView>
#include <QScrollBar>
#include <QMenu>
#include <QAction>
#include <QIcon>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QResizeEvent>
#include <QFontMetrics>

#include "core/application.h"
#include "core/songmimedata.h"
#include "core/player.h"
#include "engine/enginebase.h"
#include "playlist/playlistmanager.h"
#include "collection/collectionbackend.h"
#include "utilities/timeutils.h"

#include "rytunesbrowse.h"
#include "rytuneslibrary.h"
#include "rytunesplayerbar.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kRowHeight = 36;
constexpr int kHeaderHeight = 32;
constexpr int kThumbnailSize = 24;
constexpr int kGridSpacingX = 22;
constexpr int kGridTextHeight = 64;

QIcon ThemeIcon(const QString &name) {
  QIcon icon;
  icon.addFile(Theme::IconPath(name), QSize(20, 20), QIcon::Normal);
  icon.addFile(Theme::IconPath(name + u"-active"_s), QSize(20, 20), QIcon::Active);
  return icon;
}

void DrawBars(QPainter *painter, const QRect &rect, const bool paused) {
  painter->save();
  painter->setPen(Qt::NoPen);
  painter->setBrush(Theme::Color::kAccent);
  const int heights[3] = {paused ? 4 : 8, paused ? 4 : 12, paused ? 4 : 6};
  const int bottom = rect.center().y() + 6;
  for (int i = 0; i < 3; ++i) {
    painter->drawRect(QRect(rect.left() + i * 4, bottom - heights[i], 2, heights[i]));
  }
  painter->restore();
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Kit

namespace Kit {

QLabel *Overline(const QString &text, QWidget *parent) {
  QLabel *label = new QLabel(text.toUpper(), parent);
  label->setObjectName(u"rtOverline"_s);
  QFont font = Theme::Font(11, QFont::Bold);
  font.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
  label->setFont(font);
  return label;
}

QLabel *Label(const QString &text, const int px, const QFont::Weight weight, const QString &object_name, QWidget *parent) {
  QLabel *label = new QLabel(text, parent);
  label->setObjectName(object_name);
  label->setFont(Theme::Font(px, weight));
  return label;
}

QPushButton *Pill(const QString &text, QWidget *parent, const QString &icon, const bool primary) {
  // QSS has no icon spacing for push buttons, a space keeps the text off the icon.
  QPushButton *button = new QPushButton(icon.isEmpty() || text.isEmpty() ? text : u" "_s + text, parent);
  button->setObjectName(u"rtPill"_s);
  if (!icon.isEmpty()) {
    button->setIcon(QIcon(Theme::IconPath(primary ? icon + u"-dark"_s : icon + u"-active"_s)));
    if (button->icon().isNull() || (primary && button->icon().availableSizes().isEmpty())) button->setIcon(QIcon(Theme::IconPath(icon)));
    button->setIconSize(QSize(14, 14));
  }
  if (primary) button->setProperty("primary", true);
  button->setAutoDefault(false);
  button->setCursor(Qt::PointingHandCursor);
  return button;
}

QToolButton *CircleButton(const QString &icon, const QString &tooltip, const int size, QWidget *parent) {
  QToolButton *button = new QToolButton(parent);
  button->setObjectName(u"rtCircleButton"_s);
  button->setIcon(ThemeIcon(icon));
  button->setIconSize(QSize(18, 18));
  button->setFixedSize(size, size);
  button->setToolTip(tooltip);
  button->setCursor(Qt::PointingHandCursor);
  button->setStyleSheet(u"QToolButton#rtCircleButton { border-radius: %1px; }"_s.arg(size / 2));
  return button;
}

QString QualityText(const Song &song) {
  return PlayerBar::QualityText(song).section(u" · "_s, 0, 0).toUpper();
}

QString CountText(const int albums, const int tracks, const qint64 length_nanosec) {
  QStringList parts;
  if (albums >= 0) parts << (albums == 1 ? QObject::tr("1 album") : QObject::tr("%1 albums").arg(albums));
  parts << (tracks == 1 ? QObject::tr("1 track") : QObject::tr("%1 tracks").arg(tracks));
  if (length_nanosec > 0) {
    const qint64 minutes = length_nanosec / 1000000000LL / 60;
    parts << (minutes >= 60 ? QObject::tr("%1 hr %2 min").arg(minutes / 60).arg(minutes % 60) : QObject::tr("%1 min").arg(minutes));
  }
  return parts.join(u" · "_s);
}

}  // namespace Kit

QMenu *SongActionsMenu(BrowseHost *host, const SongList &songs, QWidget *parent, const QString &playlist_name) {

  QMenu *menu = new QMenu(parent);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  if (songs.isEmpty()) return menu;

  menu->addAction(QObject::tr("Play"), menu, [host, songs]() { host->PlaySongs(songs, 0, false); });
  menu->addAction(QObject::tr("Play next"), menu, [host, songs]() { host->PlayNext(songs); });
  menu->addAction(QObject::tr("Add to playlist"), menu, [host, songs]() { host->AppendSongs(songs); });
  menu->addAction(QObject::tr("Open in new playlist"), menu, [host, songs, playlist_name]() { host->OpenInNewPlaylist(songs, playlist_name); });
  menu->addSeparator();
  menu->addAction(QObject::tr("Edit track information…"), menu, [host, songs]() { host->EditTags(songs); });
  menu->addAction(QObject::tr("Transcode…"), menu, [host, songs]() { host->Transcode(songs); });
  menu->addAction(QObject::tr("Organize files…"), menu, [host, songs]() { host->Organize(songs); });
  menu->addAction(QObject::tr("Cover manager"), menu, [host]() { host->ShowCoverManager(); });

  // Go to the album or artist when all the songs share it.
  const QString album_key = Library::AlbumKey(songs.first());
  const QString artist = songs.first().effective_albumartist();
  bool one_album = true;
  bool one_artist = true;
  for (const Song &song : songs) {
    one_album = one_album && Library::AlbumKey(song) == album_key;
    one_artist = one_artist && song.effective_albumartist().compare(artist, Qt::CaseInsensitive) == 0;
  }
  if (one_album || one_artist) menu->addSeparator();
  if (one_album && host->library()->album(album_key)) {
    menu->addAction(QObject::tr("Go to album"), menu, [host, album_key]() { host->ShowAlbum(album_key); });
  }
  if (one_artist && host->library()->artist(artist)) {
    menu->addAction(QObject::tr("Go to artist"), menu, [host, artist]() { host->ShowArtist(artist); });
  }
  // Search the artist or the album on YouTube Music.
  if (host->HasYouTubeMusic()) {
    const QString album = songs.first().album();
    if (!artist.isEmpty()) {
      menu->addAction(QObject::tr("Search “%1” on YouTube Music").arg(QString(artist).replace(u'&', u"&&"_s)), menu, [host, artist]() { host->SearchYouTubeMusic(artist); });
    }
    if (!album.isEmpty()) {
      const QString query = artist.isEmpty() ? album : artist + u' ' + album;
      menu->addAction(QObject::tr("Search “%1” on YouTube Music").arg(QString(album).replace(u'&', u"&&"_s)), menu, [host, query]() { host->SearchYouTubeMusic(query); });
    }
  }
  return menu;

}

// ---------------------------------------------------------------------------------------------------------------------
// TrackTableModel

TrackTableModel::TrackTableModel(const QList<Column> &columns, QObject *parent)
    : QAbstractTableModel(parent),
      columns_(columns),
      number_by_position_(false),
      show_thumbnails_(false) {}

void TrackTableModel::SetSongs(const SongList &songs) {
  beginResetModel();
  songs_ = songs;
  endResetModel();
}

int TrackTableModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : static_cast<int>(songs_.count()); }

int TrackTableModel::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : static_cast<int>(columns_.count()); }

QVariant TrackTableModel::data(const QModelIndex &idx, const int role) const {

  if (!idx.isValid() || idx.row() >= songs_.count()) return QVariant();
  const Song &song = songs_[idx.row()];
  if (role == Qt::ToolTipRole && column(idx.column()) == Column::Title) return song.PrettyTitleWithArtist();
  if (role != Qt::DisplayRole) return QVariant();

  switch (column(idx.column())) {
    case Column::Number:
      return number_by_position_ ? QString::number(idx.row() + 1) : (song.track() > 0 ? QString::number(song.track()) : QString());
    case Column::Title: return song.PrettyTitle();
    case Column::Artist: return song.artist().isEmpty() ? song.effective_albumartist() : song.artist();
    case Column::Album: return song.album();
    case Column::Year: return song.year() > 0 ? QString::number(song.year()) : QString();
    case Column::Quality: return Kit::QualityText(song);
    case Column::Heart: return QString();
    case Column::Time: return song.length_nanosec() > 0 ? Utilities::PrettyTimeNanosec(song.length_nanosec()) : QString();
  }
  return QVariant();

}

QVariant TrackTableModel::headerData(const int section, const Qt::Orientation orientation, const int role) const {

  if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
  switch (column(section)) {
    case Column::Number: return u"#"_s;
    case Column::Title: return tr("Title").toUpper();
    case Column::Artist: return tr("Artist").toUpper();
    case Column::Album: return tr("Album").toUpper();
    case Column::Year: return tr("Year").toUpper();
    case Column::Quality: return tr("Quality").toUpper();
    case Column::Heart: return QString();
    case Column::Time: return tr("Time").toUpper();
  }
  return QVariant();

}

Qt::ItemFlags TrackTableModel::flags(const QModelIndex &idx) const {
  return QAbstractTableModel::flags(idx) | Qt::ItemIsDragEnabled;
}

QStringList TrackTableModel::mimeTypes() const { return QStringList() << u"text/uri-list"_s; }

QMimeData *TrackTableModel::mimeData(const QModelIndexList &indexes) const {

  // Dragged songs drop into playlists like songs from the collection pane.
  SongMimeData *data = new SongMimeData;
  QList<QUrl> urls;
  QList<int> rows;
  for (const QModelIndex &idx : indexes) {
    if (!rows.contains(idx.row())) rows << idx.row();
  }
  std::sort(rows.begin(), rows.end());
  for (const int row : std::as_const(rows)) {
    data->songs << songs_[row];
    urls << songs_[row].url();
  }
  data->setUrls(urls);
  return data;

}

// ---------------------------------------------------------------------------------------------------------------------
// TrackTable

TrackTable::TrackTable(BrowseHost *host, const QList<TrackTableModel::Column> &columns, QWidget *parent)
    : QTreeView(parent),
      host_(host),
      model_(new TrackTableModel(columns, this)),
      fit_(false),
      playing_(false) {

  setObjectName(u"rtTrackTable"_s);
  setModel(model_);
  setItemDelegate(new TrackTableDelegate(this));
  setRootIsDecorated(false);
  setUniformRowHeights(true);
  setAllColumnsShowFocus(true);
  setSelectionMode(QAbstractItemView::ExtendedSelection);
  setSelectionBehavior(QAbstractItemView::SelectRows);
  setEditTriggers(QAbstractItemView::NoEditTriggers);
  setDragEnabled(true);
  setDragDropMode(QAbstractItemView::DragOnly);
  setMouseTracking(true);
  setFrameShape(QFrame::NoFrame);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  header()->setStretchLastSection(false);
  header()->setSectionsMovable(false);
  header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  header()->setFixedHeight(kHeaderHeight);
  header()->setHighlightSections(false);
  header()->setObjectName(u"rtTrackTableHeader"_s);

  QObject::connect(this, &QTreeView::doubleClicked, this, [this](const QModelIndex &idx) { Q_EMIT SongActivated(idx.row()); });
  PlaylistManager *playlist_manager = &*host_->app()->playlist_manager();
  QObject::connect(playlist_manager, &PlaylistManager::CurrentSongChanged, this, &TrackTable::CurrentSongChanged);
  Player *player = &*host_->app()->player();
  QObject::connect(player, &Player::Playing, this, [this]() { playing_ = true; viewport()->update(); });
  QObject::connect(player, &Player::Paused, this, [this]() { playing_ = false; viewport()->update(); });
  QObject::connect(host_->library(), &Library::CoverLoaded, viewport(), qOverload<>(&QWidget::update));
  QObject::connect(player, &Player::Stopped, this, [this]() { current_url_.clear(); viewport()->update(); });
  CurrentSongChanged(playlist_manager->active() ? playlist_manager->active()->current_item_metadata() : Song());
  UpdateColumnWidths();

}

void TrackTable::SetSongs(const SongList &songs) {
  model_->SetSongs(songs);
  UpdateColumnWidths();
  if (fit_) updateGeometry();
}

void TrackTable::SetFitToContents(const bool fit) {
  fit_ = fit;
  setVerticalScrollBarPolicy(fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
  setSizePolicy(QSizePolicy::Expanding, fit ? QSizePolicy::Fixed : QSizePolicy::Expanding);
  updateGeometry();
}

QSize TrackTable::sizeHint() const {
  if (!fit_) return QTreeView::sizeHint();
  const int header_height = header()->isHidden() ? 0 : kHeaderHeight;
  return QSize(QTreeView::sizeHint().width(), header_height + model_->rowCount() * kRowHeight + 2);
}

SongList TrackTable::SelectedSongs() const {
  SongList songs;
  QModelIndexList rows = selectionModel()->selectedRows();
  std::sort(rows.begin(), rows.end());
  for (const QModelIndex &idx : std::as_const(rows)) songs << model_->songs().value(idx.row());
  return songs;
}

QPixmap TrackTable::Thumbnail(const Song &song, const int size) const {
  return host_->library()->Cover(Library::AlbumKey(song), size);
}

bool TrackTable::IsCurrent(const Song &song) const {
  return !current_url_.isEmpty() && song.url() == current_url_;
}

void TrackTable::CurrentSongChanged(const Song &song) {
  current_url_ = song.url();
  const EngineBase::State state = host_->app()->player()->GetState();
  playing_ = state == EngineBase::State::Playing;
  viewport()->update();
}

void TrackTable::ScrollToLetter(const QChar letter) {

  // The first song whose artist starts with the letter (or with a digit or symbol for #).
  const SongList &songs = model_->songs();
  for (int i = 0; i < songs.count(); ++i) {
    const QString artist = model_->data(model_->index(i, 0), Qt::DisplayRole).toString();
    const QString name = songs[i].effective_albumartist();
    const QChar first = name.isEmpty() ? u'#' : name.at(0).toUpper();
    const bool match = letter == u'#' ? !first.isLetter() : first == letter;
    Q_UNUSED(artist)
    if (match) {
      scrollTo(model_->index(i, 0), QAbstractItemView::PositionAtTop);
      return;
    }
  }

}

void TrackTable::contextMenuEvent(QContextMenuEvent *e) {

  const QModelIndex idx = indexAt(e->pos());
  if (idx.isValid() && !selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
    selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  }
  const SongList songs = SelectedSongs();
  if (songs.isEmpty()) return;
  SongActionsMenu(host_, songs, this, playlist_name_)->popup(e->globalPos());

}

void TrackTable::mouseReleaseEvent(QMouseEvent *e) {

  // The heart toggles the song's rating between favourite and none.
  const QModelIndex idx = indexAt(e->pos());
  if (e->button() == Qt::LeftButton && idx.isValid() && model_->column(idx.column()) == TrackTableModel::Column::Heart) {
    const Song song = model_->songs().value(idx.row());
    if (song.id() > 0) {
      const float rating = song.rating() >= 0.99F ? 0.0F : 1.0F;
      host_->app()->collection_backend()->UpdateSongRatingAsync(song.id(), rating);
    }
    e->accept();
    return;
  }
  QTreeView::mouseReleaseEvent(e);

}

void TrackTable::resizeEvent(QResizeEvent *e) {
  QTreeView::resizeEvent(e);
  UpdateColumnWidths();
}

void TrackTable::UpdateColumnWidths() {

  // Fixed widths for the small columns, the text columns share what's left, the title gets more.
  const QList<TrackTableModel::Column> &columns = model_->columns();
  int fixed = 0;
  int text_weight = 0;
  for (int i = 0; i < columns.count(); ++i) {
    if (isColumnHidden(i)) continue;
    switch (columns[i]) {
      case TrackTableModel::Column::Number: fixed += 44; break;
      case TrackTableModel::Column::Year: fixed += 64; break;
      case TrackTableModel::Column::Quality: fixed += 96; break;
      case TrackTableModel::Column::Heart: fixed += 40; break;
      case TrackTableModel::Column::Time: fixed += 64; break;
      case TrackTableModel::Column::Title: text_weight += 3; break;
      default: text_weight += 2; break;
    }
  }
  const int available = qMax(0, viewport()->width() - fixed);
  for (int i = 0; i < columns.count(); ++i) {
    if (isColumnHidden(i)) continue;
    int width = 0;
    switch (columns[i]) {
      case TrackTableModel::Column::Number: width = 44; break;
      case TrackTableModel::Column::Year: width = 64; break;
      case TrackTableModel::Column::Quality: width = 96; break;
      case TrackTableModel::Column::Heart: width = 40; break;
      case TrackTableModel::Column::Time: width = 64; break;
      case TrackTableModel::Column::Title: width = text_weight > 0 ? available * 3 / text_weight : 0; break;
      default: width = text_weight > 0 ? available * 2 / text_weight : 0; break;
    }
    header()->resizeSection(i, width);
  }

}

// ---------------------------------------------------------------------------------------------------------------------
// TrackTableDelegate

TrackTableDelegate::TrackTableDelegate(TrackTable *table) : QStyledItemDelegate(table), table_(table) {}

QSize TrackTableDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const {
  Q_UNUSED(idx)
  return QSize(option.rect.width(), kRowHeight);
}

void TrackTableDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const {

  TrackTableModel *model = table_->track_model();
  const Song &song = model->songs()[idx.row()];
  const TrackTableModel::Column column = model->column(idx.column());
  const bool current = table_->IsCurrent(song);
  const bool selected = option.state & QStyle::State_Selected;
  const bool hover = option.state & QStyle::State_MouseOver;
  const bool first = idx.column() == 0;
  const bool last = idx.column() == model->columnCount() - 1;

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);

  // Row background with rounded row ends, and the 1px separator.
  QColor background = Qt::transparent;
  if (selected) background = Theme::Color::kControl;
  else if (current) background = Theme::Color::kRowPlaying;
  else if (hover) background = Theme::Color::kPanel;
  QRectF rect = option.rect;
  if (background.alpha() > 0) {
    QPainterPath path;
    const qreal r = 6;
    QRectF r_rect = rect.adjusted(first ? 0 : -r, 1, last ? 0 : r, -1);
    path.addRoundedRect(r_rect, r, r);
    painter->setClipRect(option.rect);
    painter->fillPath(path, background);
    painter->setClipping(false);
  }
  else {
    painter->setPen(Theme::Color::kBorderSubtle);
    painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
  }

  const QRect text_rect = option.rect.adjusted(first ? 10 : 6, 0, -6, 0);
  QColor color = column == TrackTableModel::Column::Title ? Theme::Color::kTextPrimary : Theme::Color::kTextSecondary;
  QFont font = Theme::Font(13, column == TrackTableModel::Column::Title ? QFont::Medium : QFont::Normal);
  if (current && (column == TrackTableModel::Column::Title || column == TrackTableModel::Column::Number)) {
    color = Theme::Color::kAccent;
    font.setWeight(QFont::DemiBold);
  }

  switch (column) {
    case TrackTableModel::Column::Number:
      if (current) {
        DrawBars(painter, text_rect, !table_->is_playing());
      }
      else {
        painter->setFont(Theme::Font(12));
        painter->setPen(Theme::Color::kTextTertiary);
        painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, idx.data().toString());
      }
      break;
    case TrackTableModel::Column::Heart:{
      const bool loved = song.rating() >= 0.99F;
      if (loved || hover || selected) {
        const QPixmap heart = QIcon(Theme::IconPath(loved ? u"heart-filled-accent"_s : u"heart"_s)).pixmap(16, 16);
        painter->drawPixmap(QRect(option.rect.center().x() - 8, option.rect.center().y() - 8, 16, 16), heart);
      }
      break;
    }
    case TrackTableModel::Column::Quality:{
      // A small grey badge, "MP3 64K".
      QString text = idx.data().toString();
      if (song.bitrate() > 0 && !Library::IsLossless(song)) text += u" %1K"_s.arg(song.bitrate());
      if (text.isEmpty()) break;
      const QFont badge_font = Theme::Font(9, QFont::Bold);
      const int badge_width = QFontMetrics(badge_font).horizontalAdvance(text) + 10;
      const QRectF badge(text_rect.left(), text_rect.center().y() - 8, badge_width, 16);
      painter->setPen(Qt::NoPen);
      painter->setBrush(Theme::Color::kQualityBadgeBg);
      painter->drawRoundedRect(badge, 3, 3);
      painter->setFont(badge_font);
      painter->setPen(Theme::Color::kQualityBadgeText);
      painter->drawText(badge, Qt::AlignCenter, text);
      break;
    }
    case TrackTableModel::Column::Time:{
      painter->setFont(Theme::Font(13));
      painter->setPen(Theme::Color::kTextSecondary);
      painter->drawText(text_rect, Qt::AlignRight | Qt::AlignVCenter, idx.data().toString());
      break;
    }
    case TrackTableModel::Column::Title:{
      QRect title_rect = text_rect;
      if (model->show_thumbnails()) {
        const QPixmap thumbnail = table_->Thumbnail(song, kThumbnailSize);
        painter->drawPixmap(QRect(title_rect.left(), title_rect.center().y() - kThumbnailSize / 2, kThumbnailSize, kThumbnailSize), thumbnail);
        title_rect.setLeft(title_rect.left() + kThumbnailSize + 12);
      }
      painter->setFont(font);
      painter->setPen(color);
      painter->drawText(title_rect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(idx.data().toString(), Qt::ElideRight, title_rect.width()));
      break;
    }
    default:
      painter->setFont(font);
      painter->setPen(color);
      painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(idx.data().toString(), Qt::ElideRight, text_rect.width()));
      break;
  }

  painter->restore();

}

// ---------------------------------------------------------------------------------------------------------------------
// AlbumGridModel

AlbumGridModel::AlbumGridModel(QObject *parent) : QAbstractListModel(parent), library_(nullptr) {}

void AlbumGridModel::SetAlbums(const QStringList &keys, Library *library) {
  beginResetModel();
  keys_ = keys;
  library_ = library;
  endResetModel();
}

int AlbumGridModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : static_cast<int>(keys_.count()); }

QModelIndex AlbumGridModel::IndexOf(const QString &key) const {
  const qsizetype row = keys_.indexOf(key);
  return row < 0 ? QModelIndex() : index(static_cast<int>(row));
}

QVariant AlbumGridModel::data(const QModelIndex &idx, const int role) const {

  if (!idx.isValid() || !library_) return QVariant();
  const QString key = keys_.value(idx.row());
  const Album *album = library_->album(key);
  if (!album) return QVariant();
  switch (role) {
    case Qt::DisplayRole: return album->title;
    case Qt::ToolTipRole: return QString(album->artist + u" – "_s + album->title);
    case Role_Key: return key;
    case Role_Artist: return album->artist;
    case Role_Meta: return album->MetaText();
    default: return QVariant();
  }

}

// ---------------------------------------------------------------------------------------------------------------------
// AlbumGrid

AlbumGrid::AlbumGrid(BrowseHost *host, QWidget *parent)
    : QListView(parent),
      host_(host),
      model_(new AlbumGridModel(this)),
      cover_size_(180),
      max_columns_(0),
      fit_(false) {

  setObjectName(u"rtAlbumGrid"_s);
  setModel(model_);
  setItemDelegate(new AlbumGridDelegate(this, host_->library()));
  setViewMode(QListView::IconMode);
  setResizeMode(QListView::Adjust);
  setMovement(QListView::Static);
  setUniformItemSizes(true);
  setSelectionMode(QAbstractItemView::SingleSelection);
  setMouseTracking(true);
  setFrameShape(QFrame::NoFrame);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setSpacing(0);
  setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  verticalScrollBar()->setSingleStep(24);
  setDragEnabled(false);

  QObject::connect(this, &QListView::activated, this, [this](const QModelIndex &idx) { host_->ShowAlbum(idx.data(AlbumGridModel::Role_Key).toString()); });
  QObject::connect(host_->library(), &Library::CoverLoaded, viewport(), qOverload<>(&QWidget::update));

}

void AlbumGrid::SetAlbums(const QStringList &keys) {
  model_->SetAlbums(keys, host_->library());
  UpdateGrid();
}

void AlbumGrid::SetFitToContents(const bool fit) {
  fit_ = fit;
  setVerticalScrollBarPolicy(fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
  setSizePolicy(QSizePolicy::Expanding, fit ? QSizePolicy::Fixed : QSizePolicy::Expanding);
  UpdateGrid();
}

QSize AlbumGrid::sizeHint() const {
  if (!fit_) return QListView::sizeHint();
  const int columns = qMax(1, viewport()->width() / qMax(1, gridSize().width()));
  const int rows = (model_->rowCount() + columns - 1) / columns;
  return QSize(QListView::sizeHint().width(), rows * gridSize().height());
}

void AlbumGrid::resizeEvent(QResizeEvent *e) {
  QListView::resizeEvent(e);
  UpdateGrid();
}

void AlbumGrid::UpdateGrid() {

  // Columns of 210–260px covers with 22px gaps, as many as fit (5 at the design width), or at most max_columns_.
  // QListView keeps a few pixels at the right edge, a full-width row would wrap.
  const int width = qMax(200, viewport()->width() - 8);
  int columns = qMax(1, (width + kGridSpacingX) / (210 + kGridSpacingX));
  if (max_columns_ > 0) columns = qMin(columns, max_columns_);
  const int cell = width / columns;
  cover_size_ = qMin(260, cell - kGridSpacingX);
  const QSize grid(cell, cover_size_ + kGridTextHeight + 28);
  if (gridSize() != grid) setGridSize(grid);
  if (fit_) {
    updateGeometry();
    setFixedHeight(sizeHint().height());
  }
  viewport()->update();

}

QRect AlbumGrid::PlayButtonRect(const QRect &item_rect) const {
  return QRect(item_rect.left() + cover_size_ - 52, item_rect.top() + cover_size_ - 52, 40, 40);
}

void AlbumGrid::mouseMoveEvent(QMouseEvent *e) {
  const QModelIndex idx = indexAt(e->pos());
  if (idx != hover_index_) {
    hover_index_ = idx;
    viewport()->update();
  }
  setCursor(idx.isValid() ? Qt::PointingHandCursor : Qt::ArrowCursor);
  QListView::mouseMoveEvent(e);
}

void AlbumGrid::leaveEvent(QEvent *e) {
  hover_index_ = QModelIndex();
  viewport()->update();
  QListView::leaveEvent(e);
}

void AlbumGrid::mouseReleaseEvent(QMouseEvent *e) {

  const QModelIndex idx = indexAt(e->pos());
  if (e->button() == Qt::LeftButton && idx.isValid()) {
    const QString key = idx.data(AlbumGridModel::Role_Key).toString();
    if (PlayButtonRect(visualRect(idx)).contains(e->pos())) {
      if (const Album *album = host_->library()->album(key)) host_->PlaySongs(album->songs, 0, false);
    }
    else {
      host_->ShowAlbum(key);
    }
    e->accept();
    return;
  }
  QListView::mouseReleaseEvent(e);

}

void AlbumGrid::contextMenuEvent(QContextMenuEvent *e) {
  const QModelIndex idx = indexAt(e->pos());
  if (!idx.isValid()) return;
  const Album *album = host_->library()->album(idx.data(AlbumGridModel::Role_Key).toString());
  if (!album) return;
  SongActionsMenu(host_, album->songs, this, album->title)->popup(e->globalPos());
}

// ---------------------------------------------------------------------------------------------------------------------
// AlbumGridDelegate

AlbumGridDelegate::AlbumGridDelegate(AlbumGrid *grid, Library *library) : QStyledItemDelegate(grid), grid_(grid), library_(library) {}

QSize AlbumGridDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const {
  Q_UNUSED(option)
  Q_UNUSED(idx)
  return grid_->gridSize();
}

void AlbumGridDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const {

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setRenderHint(QPainter::SmoothPixmapTransform);

  const int size = grid_->cover_size();
  const QRect cover_rect(option.rect.left(), option.rect.top(), size, size);
  const QString key = idx.data(AlbumGridModel::Role_Key).toString();
  const qreal dpr = painter->device()->devicePixelRatioF();
  QPixmap cover = library_->Cover(key, static_cast<int>(size * dpr));
  cover.setDevicePixelRatio(dpr);
  QPainterPath path;
  path.addRoundedRect(QRectF(cover_rect), 4, 4);
  painter->setClipPath(path);
  painter->drawPixmap(cover_rect, cover);
  painter->setClipping(false);

  const bool hover = idx == grid_->hover_index();
  if (hover || (option.state & QStyle::State_HasFocus && grid_->hasFocus())) {
    // The white play button on hover.
    const QRect play(cover_rect.right() - 51, cover_rect.bottom() - 51, 40, 40);
    painter->setPen(Qt::NoPen);
    painter->setBrush(Qt::white);
    painter->drawEllipse(play);
    painter->drawPixmap(play.adjusted(11, 11, -11, -11), QIcon(Theme::IconPath(u"play-dark"_s)).pixmap(18, 18));
  }
  if (option.state & QStyle::State_HasFocus && grid_->hasFocus()) {
    painter->setPen(QPen(Theme::Color::kAccent, 2));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(cover_rect).adjusted(1, 1, -1, -1), 4, 4);
  }

  // Title 14/600, artist 13 secondary, "year · format" 12 tertiary.
  QRect text_rect(option.rect.left(), cover_rect.bottom() + 10, size, 20);
  QFont title_font = Theme::Font(14, QFont::DemiBold);
  painter->setFont(title_font);
  painter->setPen(Theme::Color::kTextPrimary);
  painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(title_font).elidedText(idx.data().toString(), Qt::ElideRight, size));
  text_rect.translate(0, 19);
  QFont artist_font = Theme::Font(13);
  painter->setFont(artist_font);
  painter->setPen(Theme::Color::kTextSecondary);
  painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(artist_font).elidedText(idx.data(AlbumGridModel::Role_Artist).toString(), Qt::ElideRight, size));
  text_rect.translate(0, 17);
  painter->setFont(Theme::Font(12));
  painter->setPen(Theme::Color::kTextTertiary);
  painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, idx.data(AlbumGridModel::Role_Meta).toString());

  painter->restore();

}

}  // namespace RyTunes
