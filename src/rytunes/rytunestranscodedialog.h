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

#ifndef RYTUNESTRANSCODEDIALOG_H
#define RYTUNESTRANSCODEDIALOG_H

#include <QObject>

class QEvent;
class QPushButton;
class QStackedWidget;
class QMimeData;
class TranscodeDialog;
class Ui_TranscodeDialog;

namespace RyTunes {

// Restyles the Transcode music dialog for the ryTunes Dark theme (screen 30):
// FILES TO TRANSCODE with the buttons in its header row, a drop zone for files and folders that becomes the file list once files are added,
// the OUTPUT card, and Close · Start transcoding in the footer, with Start disabled until there are files.
class TranscodeDialogStyler : public QObject {
  Q_OBJECT

 public:
  struct Buttons {
    QPushButton *start = nullptr;
    QPushButton *cancel = nullptr;
    QPushButton *close = nullptr;
  };
  explicit TranscodeDialogStyler(TranscodeDialog *dialog, Ui_TranscodeDialog *ui, const Buttons &buttons);

 protected:
  bool eventFilter(QObject *object, QEvent *event) override;

 private Q_SLOTS:
  void FilesChanged();

 private:
  void SetUpFiles();
  void SetUpOutput();
  void SetUpFooter();
  bool AddDropped(const QMimeData *mime_data);

 private:
  TranscodeDialog *dialog_;
  Ui_TranscodeDialog *ui_;
  Buttons buttons_;
  QStackedWidget *files_stack_;
  QWidget *drop_zone_;
};

}  // namespace RyTunes

#endif  // RYTUNESTRANSCODEDIALOG_H
