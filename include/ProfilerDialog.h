/*
 * ProfilerDialog.h - live view of the AudioEngineProfiler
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

#ifndef LMMS_GUI_PROFILER_DIALOG_H
#define LMMS_GUI_PROFILER_DIALOG_H

#include <QDialog>
#include <QString>

class QLabel;
class QProgressBar;
class QTimer;

namespace lmms::gui
{

//! Live profiling view: overall audio CPU load and the time spent in note
//! setup, instruments, effects and mixing, shown as percentages of the audio
//! period budget. It can also write the per-period timings to a log file.
class ProfilerDialog : public QDialog
{
	Q_OBJECT
public:
	explicit ProfilerDialog( QWidget* parent = nullptr );

private slots:
	void refresh();
	void startLogging();
	void stopLogging();

private:
	void updateLogLabel();

	QProgressBar* m_totalBar = nullptr;
	QProgressBar* m_stageBars[4] = {nullptr, nullptr, nullptr, nullptr};
	QLabel* m_totalLabel = nullptr;
	QLabel* m_logLabel = nullptr;
	QTimer* m_timer = nullptr;
	QString m_logPath;
	bool m_logging = false;
};

} // namespace lmms::gui

#endif // LMMS_GUI_PROFILER_DIALOG_H
