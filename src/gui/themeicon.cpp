/*
    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include "themeicon.h"

static QString bundledImage(const QString &file)
{
	return QStringLiteral(":/icons/images/") + file;
}

QIcon themeIcon(const QString &name, const QString &fallback,
		const QString &disabledFallback)
{
	if (QIcon::hasThemeIcon(name)) {
		return QIcon::fromTheme(name);
	}

	QIcon icon(bundledImage(fallback));
	if (!disabledFallback.isEmpty()) {
		icon.addFile(bundledImage(disabledFallback), QSize(), QIcon::Disabled);
	}
	return icon;
}

QPixmap themePixmap(const QString &name, const QString &fallback,
		    const QString &disabledFallback, bool disabled)
{
	QSize size = QPixmap(bundledImage(fallback)).size();
	if (size.isEmpty()) {
		size = QSize(16, 16);
	}

	return themeIcon(name, fallback, disabledFallback).pixmap(size,
			disabled ? QIcon::Disabled : QIcon::Normal);
}
