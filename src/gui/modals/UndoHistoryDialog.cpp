/*
 * UndoHistoryDialog.cpp - list and replay the ProjectJournal history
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

#include "UndoHistoryDialog.h"

#include <QBrush>
#include <QColor>
#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVariant>
#include <QVBoxLayout>

#include "Engine.h"
#include "GuiApplication.h"
#include "MainWindow.h"
#include "ProjectJournal.h"
#include "Song.h"

namespace lmms::gui
{

UndoHistoryDialog::UndoHistoryDialog( QWidget* parent ) :
	QDialog( parent )
{
	setWindowTitle( tr( "Undo History" ) );
	setMinimumSize( 540, 420 );

	auto* layout = new QVBoxLayout( this );

	auto* hint = new QLabel( tr( "Double-click an entry to jump to that point in the history." ), this );
	hint->setWordWrap( true );
	layout->addWidget( hint );

	m_list = new QListWidget( this );
	m_list->setAlternatingRowColors( true );
	connect( m_list, &QListWidget::itemDoubleClicked,
		this, &UndoHistoryDialog::jumpToSelected );
	layout->addWidget( m_list, 1 );

	auto* buttons = new QHBoxLayout;
	m_undoButton = new QPushButton( tr( "Undo" ), this );
	connect( m_undoButton, &QPushButton::clicked, this, &UndoHistoryDialog::undo );
	buttons->addWidget( m_undoButton );

	m_redoButton = new QPushButton( tr( "Redo" ), this );
	connect( m_redoButton, &QPushButton::clicked, this, &UndoHistoryDialog::redo );
	buttons->addWidget( m_redoButton );

	m_jumpButton = new QPushButton( tr( "Jump to selected" ), this );
	connect( m_jumpButton, &QPushButton::clicked, this, &UndoHistoryDialog::jumpToSelected );
	buttons->addWidget( m_jumpButton );

	buttons->addStretch( 1 );
	auto* box = new QDialogButtonBox( QDialogButtonBox::Close, this );
	connect( box, &QDialogButtonBox::rejected, this, &QDialog::reject );
	buttons->addWidget( box );
	layout->addLayout( buttons );

	refresh();
}


void UndoHistoryDialog::refresh()
{
	const auto* journal = Engine::projectJournal();
	const auto entries = journal->history();

	m_list->clear();

	int markerIndex = 0;
	QListWidgetItem* lastPast = nullptr;
	for( const auto& entry : entries )
	{
		auto* item = new QListWidgetItem( m_list );
		QString text = tr( "%1. %2" ).arg( entry.sequence ).arg(
			entry.label.isEmpty() ? tr( "(unnamed change)" ) : entry.label );
		if( entry.undone )
		{
			text += tr( "  (undone)" );
			QFont f = item->font();
			f.setItalic( true );
			item->setFont( f );
			item->setForeground( QBrush( QColor( 140, 140, 140 ) ) );
		}
		else
		{
			lastPast = item;
		}
		item->setText( text );
		item->setData( Qt::UserRole, QVariant::fromValue<qulonglong>( entry.sequence ) );
		item->setData( Qt::UserRole + 1, entry.undone );
		if( !entry.undone ) { markerIndex = m_list->count(); }
	}

	auto* marker = new QListWidgetItem( tr( "── current state ──" ), m_list );
	marker->setFlags( Qt::NoItemFlags );
	marker->setTextAlignment( Qt::AlignCenter );
	m_list->insertItem( markerIndex, marker );

	if( lastPast != nullptr ) { m_list->setCurrentItem( lastPast ); }

	m_undoButton->setEnabled( journal->canUndo() || journal->hasPendingTrackDeletion() );
	m_redoButton->setEnabled( journal->canRedo() );
	m_jumpButton->setEnabled( m_list->currentItem() != nullptr
		&& ( m_list->currentItem()->flags() & Qt::ItemIsEnabled ) );
}


void UndoHistoryDialog::undo()
{
	auto* journal = Engine::projectJournal();
	if( !journal->undoPendingTrackDeletion() )
	{
		journal->undo();
	}
	else
	{
		Engine::getSong()->setModified();
	}
	refresh();
	updateMainWindowButtons();
}


void UndoHistoryDialog::redo()
{
	Engine::projectJournal()->redo();
	refresh();
	updateMainWindowButtons();
}


void UndoHistoryDialog::jumpToSelected()
{
	auto* item = m_list->currentItem();
	if( item == nullptr || !( item->flags() & Qt::ItemIsEnabled ) ) { return; }

	const auto sequence = item->data( Qt::UserRole ).toULongLong();
	const bool undone = item->data( Qt::UserRole + 1 ).toBool();

	if( undone ) { Engine::projectJournal()->redoTo( sequence ); }
	else { Engine::projectJournal()->undoTo( sequence ); }

	refresh();
	updateMainWindowButtons();
}


void UndoHistoryDialog::updateMainWindowButtons()
{
	if( getGUI() != nullptr && getGUI()->mainWindow() != nullptr )
	{
		getGUI()->mainWindow()->updateUndoRedoButtons();
	}
}

} // namespace lmms::gui
