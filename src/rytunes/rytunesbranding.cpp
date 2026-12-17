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

#include <QRegularExpression>

#include "rytunesbranding.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

BrandingTranslator::BrandingTranslator(QObject *parent) : QTranslator(parent) {}

QString BrandingTranslator::Rebrand(const QString &text) {

  if (!text.contains("Strawberry"_L1)) return QString();

  // Strings about the upstream project itself keep its name: the About credits, sponsoring Strawberry's author and upstream downloads.
  if (text.contains("sponsor"_L1, Qt::CaseInsensitive) || text.contains("strawberrymusicplayer.org"_L1) || text.contains("Rosetta"_L1)) {
    return QString();
  }

  static const QRegularExpression full_name_regex(u"\\bStrawberry Music Player\\b"_s);
  static const QRegularExpression name_regex(u"\\bStrawberry\\b"_s);

  QString result = text;
  result.replace(full_name_regex, QLatin1String(kDisplayName));
  result.replace(name_regex, QLatin1String(kDisplayName));
  return result;

}

QString BrandingTranslator::translate(const char *context, const char *source_text, const char *disambiguation, const int n) const {

  Q_UNUSED(disambiguation)
  Q_UNUSED(n)

  if (!source_text) return QString();

  // The About dialog credits Strawberry by name.
  if (context && qstrcmp(context, "AboutDialog") == 0) return QString();

  return Rebrand(QString::fromUtf8(source_text));

}

}  // namespace RyTunes
