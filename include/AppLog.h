/*
 * AppLog.h - small in-memory log of warnings and errors
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_APP_LOG_H
#define LMMS_APP_LOG_H

#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QStringList>

namespace lmms
{

//! Keeps the most recent warnings/errors so they can be shown in the UI
//! instead of disappearing into the console. Thread-safe: the audio and
//! plugin threads may log too.
class AppLog
{
public:
	static constexpr int MaxEntries = 500;

	void append( const QString& message )
	{
		const QMutexLocker locker( &m_mutex );
		m_messages.append( message );
		while( m_messages.size() > MaxEntries ) { m_messages.removeFirst(); }
	}

	QStringList messages() const
	{
		const QMutexLocker locker( &m_mutex );
		return m_messages;
	}

	void clear()
	{
		const QMutexLocker locker( &m_mutex );
		m_messages.clear();
	}

private:
	mutable QMutex m_mutex;
	QStringList m_messages;
};

//! Convenience accessor for the global log
inline AppLog& appLog()
{
	static AppLog log;
	return log;
}

} // namespace lmms

#endif // LMMS_APP_LOG_H
