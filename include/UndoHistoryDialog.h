/*
 * UndoHistoryDialog.h - list and replay the ProjectJournal history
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

#ifndef LMMS_GUI_UNDO_HISTORY_DIALOG_H
#define LMMS_GUI_UNDO_HISTORY_DIALOG_H

#include <QDialog>

class QListWidget;
class QPushButton;

namespace lmms::gui
{

//! Shows the ProjectJournal timeline (past actions plus undone ones that can
//! be redone) and lets the user jump to any point of it.
class UndoHistoryDialog : public QDialog
{
	Q_OBJECT
public:
	explicit UndoHistoryDialog( QWidget* parent = nullptr );

private slots:
	void refresh();
	void undo();
	void redo();
	void jumpToSelected();

private:
	void updateMainWindowButtons();

	QListWidget* m_list = nullptr;
	QPushButton* m_undoButton = nullptr;
	QPushButton* m_redoButton = nullptr;
	QPushButton* m_jumpButton = nullptr;
};

} // namespace lmms::gui

#endif // LMMS_GUI_UNDO_HISTORY_DIALOG_H
