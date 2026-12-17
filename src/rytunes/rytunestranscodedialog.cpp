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

#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QGroupBox>
#include <QTreeWidget>
#include <QStackedWidget>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMouseEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QUrl>
#include <QIcon>
#include <QStyle>

#include "ui_transcodedialog.h"
#include "transcoder/transcodedialog.h"

#include "rytunestranscodedialog.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

QLabel *Overline(const QString &text, QWidget *parent) {
  QLabel *label = new QLabel(text.toUpper(), parent);
  label->setObjectName(u"rtOverline"_s);
  QFont font = Theme::Font(11, QFont::Bold);
  font.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
  label->setFont(font);
  return label;
}

}  // namespace

TranscodeDialogStyler::TranscodeDialogStyler(TranscodeDialog *dialog, Ui_TranscodeDialog *ui, const Buttons &buttons)
    : QObject(dialog),
      dialog_(dialog),
      ui_(ui),
      buttons_(buttons),
      files_stack_(nullptr),
      drop_zone_(nullptr) {

  dialog_->setWindowTitle(tr("Transcode music"));
  dialog_->setMinimumWidth(640);
  ui_->layout_transcodedialog->setContentsMargins(24, 20, 24, 16);
  ui_->layout_transcodedialog->setSpacing(10);

  SetUpFiles();
  SetUpOutput();
  SetUpFooter();

  dialog_->setAcceptDrops(true);
  dialog_->installEventFilter(this);
  FilesChanged();

}

void TranscodeDialogStyler::SetUpFiles() {

  // FILES TO TRANSCODE header row with the buttons, then the drop zone or the file list.
  QGroupBox *group = ui_->input_group;
  group->setTitle(QString());
  group->setObjectName(u"rtPlainGroup"_s);
  group->setFlat(true);

  QWidget *header = new QWidget(group);
  QHBoxLayout *header_layout = new QHBoxLayout(header);
  header_layout->setContentsMargins(0, 0, 0, 0);
  header_layout->setSpacing(8);
  header_layout->addWidget(Overline(tr("Files to transcode"), header));
  header_layout->addStretch();
  ui_->add->setText(tr("Add files…"));
  ui_->import->setText(tr("Import folder…"));
  ui_->remove->setText(tr("Remove"));
  for (QPushButton *button : {ui_->add, ui_->import, ui_->remove}) {
    button->setIcon(QIcon());
    button->setAutoDefault(false);
    button->setParent(header);
    header_layout->addWidget(button);
  }

  // The drop zone: clicking it adds files too.
  drop_zone_ = new QFrame(group);
  drop_zone_->setObjectName(u"rtDropZone"_s);
  drop_zone_->setCursor(Qt::PointingHandCursor);
  drop_zone_->setMinimumHeight(170);
  QVBoxLayout *drop_layout = new QVBoxLayout(drop_zone_);
  drop_layout->setSpacing(6);
  drop_layout->addStretch();
  QLabel *icon = new QLabel(drop_zone_);
  icon->setPixmap(QIcon(Theme::IconPath(u"upload-active"_s)).pixmap(24, 24));
  icon->setAlignment(Qt::AlignCenter);
  QLabel *title = new QLabel(tr("Drop files or folders here"), drop_zone_);
  title->setObjectName(u"rtDropTitle"_s);
  title->setAlignment(Qt::AlignCenter);
  QLabel *hint = new QLabel(tr("Or drag tracks in from your collection"), drop_zone_);
  hint->setObjectName(u"rtHelpText"_s);
  hint->setAlignment(Qt::AlignCenter);
  drop_layout->addWidget(icon);
  drop_layout->addSpacing(4);
  drop_layout->addWidget(title);
  drop_layout->addWidget(hint);
  drop_layout->addStretch();
  drop_zone_->installEventFilter(this);

  files_stack_ = new QStackedWidget(group);
  ui_->horizontalLayout->removeWidget(ui_->files);
  ui_->files->setParent(files_stack_);
  files_stack_->addWidget(drop_zone_);
  files_stack_->addWidget(ui_->files);
  ui_->files->setRootIsDecorated(false);

  // The old button column goes, its layout is emptied above.
  QLayout *old_layout = group->layout();
  while (QLayoutItem *item = old_layout->takeAt(0)) {
    if (QLayout *child = item->layout()) {
      while (QLayoutItem *child_item = child->takeAt(0)) delete child_item;
    }
    delete item;
  }
  delete old_layout;
  QVBoxLayout *layout = new QVBoxLayout(group);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(10);
  layout->addWidget(header);
  layout->addWidget(files_stack_, 1);

  QAbstractItemModel *model = ui_->files->model();
  QObject::connect(model, &QAbstractItemModel::rowsInserted, this, &TranscodeDialogStyler::FilesChanged);
  QObject::connect(model, &QAbstractItemModel::rowsRemoved, this, &TranscodeDialogStyler::FilesChanged);
  QObject::connect(model, &QAbstractItemModel::modelReset, this, &TranscodeDialogStyler::FilesChanged);
  QObject::connect(ui_->files, &QTreeWidget::itemSelectionChanged, this, &TranscodeDialogStyler::FilesChanged);

}

void TranscodeDialogStyler::SetUpOutput() {

  // OUTPUT overline over the card, the rows keep Strawberry's widgets.
  const int index = ui_->layout_transcodedialog->indexOf(ui_->output_group);
  ui_->layout_transcodedialog->insertSpacing(index, 8);
  ui_->layout_transcodedialog->insertWidget(index + 1, Overline(tr("Output"), dialog_));
  ui_->output_group->setTitle(QString());
  ui_->output_group->setObjectName(u"rtCard"_s);
  ui_->label_1->setText(tr("Audio format"));
  ui_->label_2->setText(tr("Destination"));
  ui_->select->setText(tr("Choose…"));
  ui_->options->setIcon(QIcon());
  ui_->select->setIcon(QIcon());
  ui_->preserve_dir_structure->setText(tr("Keep folder structure (only when importing a folder)"));
  // Label on the left, switch on the right.
  ui_->preserve_dir_structure->setLayoutDirection(Qt::RightToLeft);
  ui_->gridLayout->setContentsMargins(18, 12, 18, 12);
  ui_->gridLayout->setVerticalSpacing(12);
  ui_->gridLayout->setHorizontalSpacing(10);

}

void TranscodeDialogStyler::SetUpFooter() {

  // Close · Start transcoding. The buttons stay owned by the button box, only the order changes.
  QDialogButtonBox *box = ui_->button_box;
  QWidget *footer = new QWidget(dialog_);
  QHBoxLayout *footer_layout = new QHBoxLayout(footer);
  footer_layout->setContentsMargins(0, 8, 0, 0);
  footer_layout->setSpacing(8);
  footer_layout->addStretch();
  for (QPushButton *button : {buttons_.cancel, buttons_.close, buttons_.start}) {
    if (!button) continue;
    button->setParent(footer);
    button->setAutoDefault(false);
    footer_layout->addWidget(button);
  }
  if (buttons_.start) {
    buttons_.start->setProperty("primary", true);
    buttons_.start->setDefault(true);
  }
  ui_->layout_transcodedialog->replaceWidget(box, footer);
  box->hide();
  // SetWorking() hides and shows these buttons, the footer keeps their places.
  if (buttons_.cancel) buttons_.cancel->hide();

}

void TranscodeDialogStyler::FilesChanged() {

  const bool has_files = ui_->files->topLevelItemCount() > 0;
  files_stack_->setCurrentWidget(has_files ? static_cast<QWidget*>(ui_->files) : drop_zone_);
  if (buttons_.start) buttons_.start->setEnabled(has_files);
  ui_->remove->setEnabled(!ui_->files->selectedItems().isEmpty());

}

bool TranscodeDialogStyler::eventFilter(QObject *object, QEvent *event) {

  if (object == drop_zone_ && event->type() == QEvent::MouseButtonRelease) {
    QMouseEvent *mouse_event = static_cast<QMouseEvent*>(event);
    if (mouse_event->button() == Qt::LeftButton && ui_->add->isEnabled()) ui_->add->click();
    return true;
  }

  if (object == dialog_) {
    switch (event->type()) {
      case QEvent::DragEnter:{
        QDragEnterEvent *drag_event = static_cast<QDragEnterEvent*>(event);
        if (ui_->input_group->isEnabled() && drag_event->mimeData()->hasUrls()) {
          drag_event->acceptProposedAction();
          drop_zone_->setProperty("dragging", true);
          drop_zone_->style()->unpolish(drop_zone_);
          drop_zone_->style()->polish(drop_zone_);
          return true;
        }
        break;
      }
      case QEvent::DragLeave:
      case QEvent::Drop:{
        drop_zone_->setProperty("dragging", false);
        drop_zone_->style()->unpolish(drop_zone_);
        drop_zone_->style()->polish(drop_zone_);
        if (event->type() == QEvent::Drop) {
          QDropEvent *drop_event = static_cast<QDropEvent*>(event);
          if (AddDropped(drop_event->mimeData())) drop_event->acceptProposedAction();
          return true;
        }
        break;
      }
      default:
        break;
    }
  }

  return QObject::eventFilter(object, event);

}

bool TranscodeDialogStyler::AddDropped(const QMimeData *mime_data) {

  // Files are added as they are, folders are imported like Import folder… so the folder structure can be kept.
  QStringList filenames;
  const QList<QUrl> urls = mime_data->urls();
  for (const QUrl &url : urls) {
    if (!url.isLocalFile()) continue;
    const QString path = url.toLocalFile();
    const QFileInfo fileinfo(path);
    if (fileinfo.isDir()) {
      dialog_->SetImportFilenames(TranscodeDialog::AudioFilesInDirectory(path), path);
    }
    else if (fileinfo.isFile()) {
      filenames << path;
    }
  }
  if (!filenames.isEmpty()) dialog_->SetFilenames(filenames);
  return !urls.isEmpty();

}

}  // namespace RyTunes
