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

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QToolButton>

#include "core/application.h"
#include "core/player.h"
#include "covermanager/albumcoverloaderresult.h"
#include "widgets/trackslider.h"
#include "rytunestheme.h"
#include "rytunesplayerbar.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kCoverSize = 56;

QPixmap RoundedCover(const QImage &image, const int size, const qreal device_pixel_ratio) {

  QPixmap pixmap(QSize(size, size) * device_pixel_ratio);
  pixmap.setDevicePixelRatio(device_pixel_ratio);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  QPainterPath path;
  path.addRoundedRect(QRectF(0, 0, size, size), 3, 3);
  painter.setClipPath(path);
  if (image.isNull()) {
    painter.fillRect(QRect(0, 0, size, size), Theme::Color::kControl);
    painter.drawPixmap(QRect(size / 2 - 10, size / 2 - 10, 20, 20), QPixmap(Theme::IconPath(u"tracks"_s)));
  }
  else {
    const QImage scaled = image.scaled(QSize(size, size) * device_pixel_ratio, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    painter.drawImage(QRect(0, 0, size, size), scaled);
  }
  return pixmap;

}

QString ShortFormat(const Song::FileType filetype) {

  switch (filetype) {
    case Song::FileType::MPEG: return u"MP3"_s;
    case Song::FileType::MP4: return u"AAC"_s;
    case Song::FileType::OggOpus: return u"Opus"_s;
    case Song::FileType::OggVorbis: return u"Vorbis"_s;
    case Song::FileType::OggFlac:
    case Song::FileType::FLAC: return u"FLAC"_s;
    case Song::FileType::WAV: return u"WAV"_s;
    case Song::FileType::AIFF: return u"AIFF"_s;
    case Song::FileType::ALAC: return u"ALAC"_s;
    case Song::FileType::WavPack: return u"WavPack"_s;
    case Song::FileType::APE: return u"APE"_s;
    case Song::FileType::DSF:
    case Song::FileType::DSDIFF: return u"DSD"_s;
    case Song::FileType::Stream: return u"Stream"_s;
    default: return Song::TextForFiletype(filetype);
  }

}

}  // namespace

QString PlayerBar::QualityText(const Song &song) {

  if (!song.is_valid()) return QString();

  QStringList parts;
  const QString format = ShortFormat(song.filetype());
  if (!format.isEmpty() && song.filetype() != Song::FileType::Unknown) parts << format;
  if (song.samplerate() > 0) {
    const double khz = song.samplerate() / 1000.0;
    QString rate = QString::number(khz, 'f', khz == static_cast<int>(khz) ? 0 : 1) + u" kHz"_s;
    // The bit depth is only meaningful for lossless files.
    static const QList<Song::FileType> lossless{Song::FileType::FLAC, Song::FileType::OggFlac, Song::FileType::WAV, Song::FileType::AIFF, Song::FileType::ALAC, Song::FileType::WavPack, Song::FileType::APE, Song::FileType::TrueAudio, Song::FileType::DSF, Song::FileType::DSDIFF};
    if (song.bitdepth() > 0 && lossless.contains(song.filetype())) rate += u" / %1-bit"_s.arg(song.bitdepth());
    parts << rate;
  }
  else if (song.bitrate() > 0) {
    parts << u"%1k"_s.arg(song.bitrate());
  }
  return parts.join(u" · "_s);

}

PlayerBar::PlayerBar(Application *app, const Actions &actions, TrackSlider *track_slider, PlaylistSequence *sequence, QWidget *analyzer, QWidget *parent)
    : QFrame(parent),
      app_(app),
      actions_(actions),
      sequence_(sequence),
      analyzer_(analyzer),
      cover_(new QLabel(this)),
      title_(new QLabel(this)),
      artist_(new QLabel(this)),
      badge_(new QLabel(this)),
      heart_(nullptr),
      shuffle_(nullptr),
      previous_(nullptr),
      play_pause_(nullptr),
      next_(nullptr),
      repeat_(nullptr),
      lyrics_(nullptr),
      queue_(nullptr),
      device_(nullptr),
      more_(nullptr),
      volume_icon_(nullptr),
      volume_(new QSlider(Qt::Horizontal, this)),
      more_menu_(new QMenu(this)),
      show_analyzer_(nullptr) {

  setObjectName(u"rtPlayerBar"_s);
  setAttribute(Qt::WA_StyledBackground, true);
  setFixedHeight(kHeight);

  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(16, 10, 20, 10);
  layout->setSpacing(16);

  // ---------- Left: cover, title, artist, badge, heart ----------
  QWidget *left = new QWidget(this);
  QHBoxLayout *left_layout = new QHBoxLayout(left);
  left_layout->setContentsMargins(0, 0, 0, 0);
  left_layout->setSpacing(12);
  cover_->setObjectName(u"rtCover"_s);
  cover_->setFixedSize(kCoverSize, kCoverSize);
  cover_->setCursor(Qt::PointingHandCursor);
  cover_->setToolTip(tr("Now playing"));
  cover_->installEventFilter(this);
  cover_->setPixmap(RoundedCover(QImage(), kCoverSize, devicePixelRatioF()));
  left_layout->addWidget(cover_);

  QVBoxLayout *text_layout = new QVBoxLayout;
  text_layout->setContentsMargins(0, 0, 0, 0);
  text_layout->setSpacing(2);
  text_layout->addStretch();
  title_->setObjectName(u"rtTrackTitle"_s);
  title_->setFont(Theme::Font(14, QFont::DemiBold));
  title_->setCursor(Qt::PointingHandCursor);
  title_->installEventFilter(this);
  title_->setTextFormat(Qt::PlainText);
  artist_->setObjectName(u"rtTrackArtist"_s);
  artist_->setFont(Theme::Font(13));
  artist_->setTextFormat(Qt::PlainText);
  badge_->setObjectName(u"rtQualityBadge"_s);
  QFont badge_font = Theme::Font(9, QFont::Bold);
  badge_font.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
  badge_->setFont(badge_font);
  badge_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  text_layout->addWidget(title_);
  text_layout->addWidget(artist_);
  QHBoxLayout *badge_layout = new QHBoxLayout;
  badge_layout->setContentsMargins(0, 3, 0, 0);
  badge_layout->addWidget(badge_);
  badge_layout->addStretch();
  text_layout->addLayout(badge_layout);
  text_layout->addStretch();
  left_layout->addLayout(text_layout, 1);

  if (actions_.love) {
    heart_ = IconButton(u"heart-filled-accent"_s, actions_.love->text(), 32);
    heart_->setObjectName(u"rtHeart"_s);
    heart_->setEnabled(actions_.love->isEnabled());
    QObject::connect(heart_, &QToolButton::clicked, actions_.love, &QAction::trigger);
    QObject::connect(actions_.love, &QAction::changed, heart_, [this]() { heart_->setEnabled(actions_.love->isEnabled()); heart_->setVisible(actions_.love->isVisible()); });
    heart_->setVisible(actions_.love->isVisible());
    left_layout->addWidget(heart_);
  }

  // ---------- Centre: transport, seek ----------
  QWidget *centre = new QWidget(this);
  QVBoxLayout *centre_layout = new QVBoxLayout(centre);
  centre_layout->setContentsMargins(0, 0, 0, 0);
  centre_layout->setSpacing(2);
  QHBoxLayout *transport = new QHBoxLayout;
  transport->setSpacing(14);
  transport->addStretch();
  shuffle_ = IconButton(u"shuffle"_s, tr("Shuffle"));
  previous_ = IconButton(u"previous"_s, tr("Previous track"));
  play_pause_ = IconButton(u"play-dark"_s, tr("Play"), 44);
  play_pause_->setObjectName(u"rtPlayPause"_s);
  play_pause_->setIconSize(QSize(20, 20));
  next_ = IconButton(u"next"_s, tr("Next track"));
  repeat_ = IconButton(u"repeat"_s, tr("Repeat"));
  transport->addWidget(shuffle_);
  transport->addWidget(previous_);
  transport->addWidget(play_pause_);
  transport->addWidget(next_);
  transport->addWidget(repeat_);
  transport->addStretch();
  centre_layout->addLayout(transport);
  if (track_slider) {
    track_slider->setParent(centre);
    track_slider->setObjectName(u"rtSeek"_s);
    track_slider->show();
    centre_layout->addWidget(track_slider);
  }

  if (actions_.previous) QObject::connect(previous_, &QToolButton::clicked, actions_.previous, &QAction::trigger);
  if (actions_.next) QObject::connect(next_, &QToolButton::clicked, actions_.next, &QAction::trigger);
  if (actions_.play_pause) QObject::connect(play_pause_, &QToolButton::clicked, actions_.play_pause, &QAction::trigger);
  if (sequence_) {
    // Click cycles the mode, the menus with every mode are on right-click and in the more menu.
    QObject::connect(shuffle_, &QToolButton::clicked, sequence_, &PlaylistSequence::CycleShuffleMode);
    QObject::connect(repeat_, &QToolButton::clicked, sequence_, &PlaylistSequence::CycleRepeatMode);
    shuffle_->setContextMenuPolicy(Qt::CustomContextMenu);
    repeat_->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(shuffle_, &QToolButton::customContextMenuRequested, this, [this](const QPoint &pos) { sequence_->shuffle_menu()->popup(shuffle_->mapToGlobal(pos)); });
    QObject::connect(repeat_, &QToolButton::customContextMenuRequested, this, [this](const QPoint &pos) { sequence_->repeat_menu()->popup(repeat_->mapToGlobal(pos)); });
    QObject::connect(sequence_, &PlaylistSequence::ShuffleModeChanged, this, &PlayerBar::ShuffleModeChanged);
    QObject::connect(sequence_, &PlaylistSequence::RepeatModeChanged, this, &PlayerBar::RepeatModeChanged);
    ShuffleModeChanged(sequence_->shuffle_mode());
    RepeatModeChanged(sequence_->repeat_mode());
  }

  // ---------- Right: lyrics, queue, device, more, volume ----------
  QWidget *right = new QWidget(this);
  QHBoxLayout *right_layout = new QHBoxLayout(right);
  right_layout->setContentsMargins(0, 0, 0, 0);
  right_layout->setSpacing(6);
  right_layout->addStretch();
  if (analyzer_) {
    analyzer_->setParent(right);
    analyzer_->setFixedSize(120, 36);
    analyzer_->hide();
    right_layout->addWidget(analyzer_);
  }
  lyrics_ = IconButton(u"lyrics"_s, tr("Lyrics"));
  queue_ = IconButton(u"queue"_s, tr("Play queue"));
  device_ = IconButton(u"device"_s, tr("Output device"));
  more_ = IconButton(u"more"_s, tr("More"));
  volume_icon_ = IconButton(u"volume"_s, tr("Mute"));
  volume_->setObjectName(u"rtVolume"_s);
  volume_->setFixedWidth(96);
  volume_->setRange(0, 100);
  volume_->setFocusPolicy(Qt::TabFocus);
  right_layout->addWidget(lyrics_);
  right_layout->addWidget(queue_);
  right_layout->addWidget(device_);
  right_layout->addWidget(more_);
  right_layout->addSpacing(4);
  right_layout->addWidget(volume_icon_);
  right_layout->addWidget(volume_);

  QObject::connect(lyrics_, &QToolButton::clicked, this, &PlayerBar::ShowLyrics);
  QObject::connect(queue_, &QToolButton::clicked, this, &PlayerBar::ShowQueue);
  QObject::connect(device_, &QToolButton::clicked, this, &PlayerBar::ShowOutputSettings);
  if (actions_.mute) QObject::connect(volume_icon_, &QToolButton::clicked, actions_.mute, &QAction::trigger);
  QObject::connect(volume_, &QSlider::valueChanged, &*app_->player(), &Player::SetVolumeFromSlider);

  // The more menu holds what the design has no button for: stop, stop after this track, equalizer, scrobbling, shuffle and repeat modes, the analyzer.
  for (QAction *action : {actions_.stop, actions_.stop_after}) {
    if (action) more_menu_->addAction(action);
  }
  more_menu_->addSeparator();
  if (sequence_) {
    sequence_->shuffle_menu()->setTitle(tr("Shuffle"));
    sequence_->repeat_menu()->setTitle(tr("Repeat"));
    more_menu_->addMenu(sequence_->shuffle_menu());
    more_menu_->addMenu(sequence_->repeat_menu());
  }
  more_menu_->addSeparator();
  for (QAction *action : {actions_.equalizer, actions_.toggle_scrobbling, actions_.love}) {
    if (action) more_menu_->addAction(action);
  }
  if (analyzer_) {
    show_analyzer_ = more_menu_->addAction(tr("Show analyzer"));
    show_analyzer_->setCheckable(true);
    QObject::connect(show_analyzer_, &QAction::toggled, analyzer_, &QWidget::setVisible);
  }
  QObject::connect(more_, &QToolButton::clicked, this, [this]() { more_menu_->popup(more_->mapToGlobal(QPoint(more_->width() - more_menu_->sizeHint().width(), -more_menu_->sizeHint().height() - 6))); });

  // Columns of 1fr / 1.4fr / 1fr.
  layout->addWidget(left, 10);
  layout->addWidget(centre, 14);
  layout->addWidget(right, 10);

  QObject::connect(&*app_->player(), &Player::VolumeChanged, this, &PlayerBar::VolumeChanged);
  QObject::connect(&*app_->player(), &Player::MuteChanged, this, &PlayerBar::MuteChanged);
  QObject::connect(&*app_->player(), &Player::Playing, this, &PlayerBar::Playing);
  QObject::connect(&*app_->player(), &Player::Paused, this, &PlayerBar::Paused);
  QObject::connect(&*app_->player(), &Player::Stopped, this, &PlayerBar::Stopped);
  VolumeChanged(app_->player()->GetVolume());
  Stopped();

}

QToolButton *PlayerBar::IconButton(const QString &icon, const QString &tooltip, const int size) {

  QToolButton *button = new QToolButton(this);
  button->setObjectName(u"rtIconButton"_s);
  button->setToolTip(tooltip);
  button->setAccessibleName(tooltip);
  button->setAutoRaise(true);
  button->setFixedSize(size, size);
  button->setIconSize(QSize(20, 20));
  button->setFocusPolicy(Qt::TabFocus);
  SetIcon(button, icon);
  return button;

}

void PlayerBar::SetIcon(QToolButton *button, const QString &icon) {

  QIcon qicon;
  qicon.addFile(Theme::IconPath(icon), QSize(20, 20), QIcon::Normal);
  // Hover goes white, except for the accent and dark glyphs which keep their color.
  if (!icon.endsWith("-accent"_L1) && !icon.endsWith("-dark"_L1)) {
    qicon.addFile(Theme::IconPath(icon + u"-active"_s), QSize(20, 20), QIcon::Active);
  }
  button->setIcon(qicon);

}

void PlayerBar::UpdatePlayPause(const bool playing) {

  SetIcon(play_pause_, playing ? u"pause-dark"_s : u"play-dark"_s);
  play_pause_->setToolTip(playing ? tr("Pause") : tr("Play"));

}

bool PlayerBar::eventFilter(QObject *object, QEvent *event) {

  if ((object == cover_ || object == title_) && event->type() == QEvent::MouseButtonRelease) {
    QMouseEvent *mouse_event = static_cast<QMouseEvent*>(event);
    if (mouse_event->button() == Qt::LeftButton) {
      Q_EMIT ShowNowPlaying();
      return true;
    }
  }
  return QFrame::eventFilter(object, event);

}

void PlayerBar::SongChanged(const Song &song) {

  const QString title = song.PrettyTitle();
  title_->setText(fontMetrics().elidedText(title, Qt::ElideRight, 260));
  title_->setToolTip(title);
  QStringList artist_album;
  if (!song.artist().isEmpty()) artist_album << song.artist();
  artist_->setText(song.artist().isEmpty() ? song.album() : song.artist());
  const QString quality = QualityText(song);
  badge_->setText(quality.toUpper());
  badge_->setVisible(!quality.isEmpty());

}

void PlayerBar::AlbumCoverLoaded(const Song &song, const AlbumCoverLoaderResult &result) {

  Q_UNUSED(song)
  cover_image_ = result.success ? result.image_scaled : QImage();
  cover_->setPixmap(RoundedCover(cover_image_, kCoverSize, devicePixelRatioF()));

}

void PlayerBar::Playing() { UpdatePlayPause(true); }

void PlayerBar::Paused() { UpdatePlayPause(false); }

void PlayerBar::Stopped() {

  UpdatePlayPause(false);
  title_->setText(tr("Not playing"));
  title_->setToolTip(QString());
  artist_->clear();
  badge_->hide();
  cover_image_ = QImage();
  cover_->setPixmap(RoundedCover(QImage(), kCoverSize, devicePixelRatioF()));

}

void PlayerBar::VolumeChanged(const uint volume) {

  const QSignalBlocker blocker(volume_);
  volume_->setValue(static_cast<int>(volume));

}

void PlayerBar::MuteChanged(const bool mute) {
  SetIcon(volume_icon_, mute ? u"volume-muted"_s : u"volume"_s);
}

void PlayerBar::ShuffleModeChanged(const PlaylistSequence::ShuffleMode mode) {

  const bool on = mode != PlaylistSequence::ShuffleMode::Off;
  SetIcon(shuffle_, on ? u"shuffle-accent"_s : u"shuffle"_s);
  shuffle_->setToolTip(on ? tr("Shuffle: on") : tr("Shuffle: off"));

}

void PlayerBar::RepeatModeChanged(const PlaylistSequence::RepeatMode mode) {

  QString icon = u"repeat"_s;
  switch (mode) {
    case PlaylistSequence::RepeatMode::Off:
      break;
    case PlaylistSequence::RepeatMode::Track:
    case PlaylistSequence::RepeatMode::OneByOne:
      icon = u"repeat-one-accent"_s;
      break;
    default:
      icon = u"repeat-accent"_s;
      break;
  }
  SetIcon(repeat_, icon);

}

}  // namespace RyTunes
