/*
 * ControlSurfaceDialog.h - live view of the controls behind the shortcut list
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

#ifndef LMMS_GUI_CONTROL_SURFACE_DIALOG_H
#define LMMS_GUI_CONTROL_SURFACE_DIALOG_H

#include <QDialog>

class QCheckBox;
class QVBoxLayout;
class QWidget;

namespace lmms::gui
{

//! Shows the controls behind the Control Shortcuts list as live widgets,
//! grouped into knobs, faders and other controls, together with their
//! configured value ranges. Moving a widget moves the real control, since
//! both are views of the same AutomatableModel.
class ControlSurfaceDialog : public QDialog
{
	Q_OBJECT
public:
	explicit ControlSurfaceDialog( QWidget* parent = nullptr );

private:
	void rebuild();

	QCheckBox* m_showAllCheck = nullptr;
	QWidget* m_rowsWidget = nullptr;
	QVBoxLayout* m_rowsLayout = nullptr;
};

} // namespace lmms::gui

#endif // LMMS_GUI_CONTROL_SURFACE_DIALOG_H
