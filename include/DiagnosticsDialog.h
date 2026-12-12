/*
 * DiagnosticsDialog.h - build information and recent warnings/errors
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

#ifndef LMMS_GUI_DIAGNOSTICS_DIALOG_H
#define LMMS_GUI_DIAGNOSTICS_DIALOG_H

#include <QDialog>

class QPlainTextEdit;

namespace lmms::gui
{

//! Shows the build environment and the warnings/errors collected by AppLog,
//! with copy and clear buttons. Makes plugin-loading problems visible without
//! starting the application from a console.
class DiagnosticsDialog : public QDialog
{
	Q_OBJECT
public:
	explicit DiagnosticsDialog( QWidget* parent = nullptr );

private slots:
	void refresh();
	void copyToClipboard();
	void clearLog();

private:
	QString buildReport() const;

	QPlainTextEdit* m_text = nullptr;
};

} // namespace lmms::gui

#endif // LMMS_GUI_DIAGNOSTICS_DIALOG_H
