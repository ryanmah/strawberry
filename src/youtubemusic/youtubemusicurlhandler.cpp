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

#include "core/taskmanager.h"
#include "youtubemusicservice.h"
#include "youtubemusicurlhandler.h"

using namespace Qt::Literals::StringLiterals;

YouTubeMusicUrlHandler::YouTubeMusicUrlHandler(const SharedPtr<TaskManager> task_manager, YouTubeMusicService *service)
    : UrlHandler(service),
      task_manager_(task_manager),
      service_(service) {

  QObject::connect(service, &YouTubeMusicService::StreamURLFailure, this, &YouTubeMusicUrlHandler::GetStreamURLFailure);
  QObject::connect(service, &YouTubeMusicService::StreamURLSuccess, this, &YouTubeMusicUrlHandler::GetStreamURLSuccess);

}

QString YouTubeMusicUrlHandler::scheme() const { return service_->url_scheme(); }

UrlHandler::LoadResult YouTubeMusicUrlHandler::StartLoading(const QUrl &url) {

  const int task_id = task_manager_->StartTask(tr("Loading YouTube Music stream..."));
  QString error;
  const uint id = service_->GetStreamURL(url, error);
  if (id == 0) {
    CancelTask(task_id);
    return LoadResult(url, LoadResult::Type::Error, error);
  }

  requests_.insert(id, task_id);

  LoadResult ret(url);
  ret.type_ = LoadResult::Type::WillLoadAsynchronously;
  return ret;

}

void YouTubeMusicUrlHandler::GetStreamURLFailure(const uint id, const QUrl &media_url, const QString &error) {

  if (!requests_.contains(id)) return;
  CancelTask(requests_.take(id));

  Q_EMIT AsyncLoadComplete(LoadResult(media_url, LoadResult::Type::Error, error));

}

void YouTubeMusicUrlHandler::GetStreamURLSuccess(const uint id, const QUrl &media_url, const QUrl &stream_url, const Song::FileType filetype, const int samplerate, const int bit_depth, const qint64 duration) {

  if (!requests_.contains(id)) return;
  CancelTask(requests_.take(id));

  Q_EMIT AsyncLoadComplete(LoadResult(media_url, LoadResult::Type::TrackAvailable, stream_url, filetype, samplerate, bit_depth, duration));

}

void YouTubeMusicUrlHandler::CancelTask(const int task_id) {
  task_manager_->SetTaskFinished(task_id);
}
