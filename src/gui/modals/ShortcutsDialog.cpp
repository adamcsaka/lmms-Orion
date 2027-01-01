/*
 * ShortcutsDialog.cpp - unified keyboard shortcut manager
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#include "ShortcutsDialog.h"

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "AppShortcuts.h"
#include "ConfigManager.h"
#include "ControlShortcutDialog.h"
#include "ControlShortcuts.h"
#include "embed.h"


namespace lmms::gui
{

namespace
{

//! Small editor for a single application shortcut key.
class AppShortcutEditDialog : public QDialog
{
public:
	AppShortcutEditDialog( const QString& title, const QString& currentKey,
		bool overridden, QWidget* parent ) :
		QDialog( parent )
	{
		setWindowTitle( tr( "Edit shortcut" ) );
		setMinimumWidth( 360 );

		auto* layout = new QVBoxLayout( this );
		layout->addWidget( new QLabel( title, this ) );

		m_keyEdit = new QKeySequenceEdit( this );
		if( !currentKey.isEmpty() && currentKey != AppShortcuts::kDisabled )
		{
			m_keyEdit->setKeySequence( QKeySequence( currentKey ) );
		}
		layout->addWidget( m_keyEdit );

		m_disableCheck = new QCheckBox( tr( "Disable this shortcut" ), this );
		m_disableCheck->setChecked( currentKey == AppShortcuts::kDisabled );
		connect( m_disableCheck, &QCheckBox::toggled, m_keyEdit,
			&QKeySequenceEdit::setDisabled );
		layout->addWidget( m_disableCheck );

		auto* buttons = new QDialogButtonBox(
			QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
		connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
		connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
		layout->addWidget( buttons );

		auto* resetBtn = new QPushButton( tr( "Reset to default" ), this );
		connect( resetBtn, &QPushButton::clicked, this, [this]() {
			m_reset = true;
			done( QDialog::Accepted );
		} );
		layout->addWidget( resetBtn );

		Q_UNUSED( overridden )
	}

	//! "" = reset to default, AppShortcuts::kDisabled = disabled,
	//! otherwise the new key sequence string.
	QString resultKey() const
	{
		if( m_reset ) { return QString(); }
		if( m_disableCheck->isChecked() ) { return AppShortcuts::kDisabled; }
		const QString key = m_keyEdit->keySequence().toString();
		return key.isEmpty() ? AppShortcuts::kDisabled : key;
	}

	bool m_reset = false;
	QKeySequenceEdit* m_keyEdit = nullptr;
	QCheckBox* m_disableCheck = nullptr;
};

} // namespace


ShortcutsDialog::ShortcutsDialog( QWidget* parent ) :
	QDialog( parent )
{
	setWindowTitle( tr( "Keyboard Shortcuts" ) );
	setWindowIcon( embed::getIconPixmap( "keyboard" ) );
	setMinimumSize( 700, 560 );
	resize( 780, 640 );

	auto* mainLayout = new QVBoxLayout( this );

	m_filterEdit = new QLineEdit( this );
	m_filterEdit->setPlaceholderText( tr( "Filter shortcuts…" ) );
	m_filterEdit->setClearButtonEnabled( true );
	connect( m_filterEdit, &QLineEdit::textChanged,
		this, &ShortcutsDialog::onFilterChanged );
	mainLayout->addWidget( m_filterEdit );

	// ---- Section 1: per-control value shortcuts ----
	auto* controlGroup = new QGroupBox(
		tr( "Control shortcuts (multi-step values on knobs, faders, sliders, buttons)" ), this );
	auto* controlLayout = new QVBoxLayout( controlGroup );

	m_controlTree = new QTreeWidget( controlGroup );
	m_controlTree->setColumnCount( 3 );
	m_controlTree->setHeaderLabels( {
		tr( "Control" ), tr( "Shortcut" ), tr( "Steps / order" ) } );
	m_controlTree->header()->setSectionResizeMode( 0, QHeaderView::Interactive );
	m_controlTree->header()->resizeSection( 0, 320 );
	m_controlTree->header()->setSectionResizeMode( 1, QHeaderView::Interactive );
	m_controlTree->header()->resizeSection( 1, 120 );
	m_controlTree->header()->setSectionResizeMode( 2, QHeaderView::Interactive );
	m_controlTree->header()->resizeSection( 2, 160 );
	m_controlTree->setRootIsDecorated( false );
	m_controlTree->setSortingEnabled( true );
	m_controlTree->setSelectionMode( QAbstractItemView::SingleSelection );
	connect( m_controlTree, &QTreeWidget::itemDoubleClicked,
		this, &ShortcutsDialog::onControlItemActivated );
	controlLayout->addWidget( m_controlTree, 1 );

	auto* controlBtnLayout = new QHBoxLayout;
	auto* hintLabel = new QLabel(
		tr( "Tip: right-click any control and choose “Keyboard shortcut…”" ), controlGroup );
	controlBtnLayout->addWidget( hintLabel, 1 );
	auto* surfaceBtn = new QPushButton( tr( "Open Control Surface" ), controlGroup );
	surfaceBtn->setToolTip( tr( "Open the dockable Control Surface panel: every control in one place, "
		"rearrangeable and usable while editing or playing" ) );
	connect( surfaceBtn, &QPushButton::clicked, this, [this]() {
		m_controlSurfaceRequested = true;
		accept();
	} );
	controlBtnLayout->addWidget( surfaceBtn );
	auto* removeBtn = new QPushButton( tr( "Remove" ), controlGroup );
	connect( removeBtn, &QPushButton::clicked,
		this, &ShortcutsDialog::onRemoveControlShortcut );
	controlBtnLayout->addWidget( removeBtn );
	controlLayout->addLayout( controlBtnLayout );

	mainLayout->addWidget( controlGroup, 3 );

	// ---- Section 2: application shortcuts ----
	auto* appGroup = new QGroupBox(
		tr( "Application shortcuts" ), this );
	auto* appLayout = new QVBoxLayout( appGroup );

	m_appTree = new QTreeWidget( appGroup );
	m_appTree->setColumnCount( 4 );
	m_appTree->setHeaderLabels( {
		tr( "Command" ), tr( "Window" ), tr( "Shortcut" ), tr( "Default" ) } );
	// Every column is user-resizable so long command/window names stay
	// readable; the last column stretches to fill leftover space.
	m_appTree->header()->setSectionResizeMode( 0, QHeaderView::Interactive );
	m_appTree->header()->resizeSection( 0, 340 );
	m_appTree->header()->setSectionResizeMode( 1, QHeaderView::Interactive );
	m_appTree->header()->resizeSection( 1, 180 );
	m_appTree->header()->setSectionResizeMode( 2, QHeaderView::Interactive );
	m_appTree->header()->resizeSection( 2, 110 );
	m_appTree->header()->setSectionResizeMode( 3, QHeaderView::Interactive );
	m_appTree->header()->resizeSection( 3, 90 );
	m_appTree->header()->setStretchLastSection( false );
	m_appTree->setWordWrap( true );
	m_appTree->setRootIsDecorated( false );
	m_appTree->setSortingEnabled( true );
	m_appTree->setSelectionMode( QAbstractItemView::SingleSelection );
	connect( m_appTree, &QTreeWidget::itemDoubleClicked,
		this, &ShortcutsDialog::onAppItemActivated );
	appLayout->addWidget( m_appTree, 1 );

	auto* appBtnLayout = new QHBoxLayout;
	m_hideUnboundCheck = new QCheckBox( tr( "Hide commands without a key" ), appGroup );
	m_hideUnboundCheck->setToolTip( tr( "Only show entries that currently have a keyboard shortcut" ) );
	m_hideUnboundCheck->setChecked(
		ConfigManager::inst()->value( "ui", "hideunboundshortcuts", "0" ).toInt() );
	connect( m_hideUnboundCheck, &QCheckBox::toggled, this, [this]( bool checked ) {
		ConfigManager::inst()->setValue( "ui", "hideunboundshortcuts",
			checked ? QStringLiteral( "1" ) : QStringLiteral( "0" ) );
		applyFilter();
	} );
	appBtnLayout->addWidget( m_hideUnboundCheck );
	m_onlyChangedCheck = new QCheckBox( tr( "Only changed" ), appGroup );
	m_onlyChangedCheck->setToolTip( tr( "Only show entries whose shortcut differs from the default" ) );
	m_onlyChangedCheck->setChecked(
		ConfigManager::inst()->value( "ui", "onlychangedshortcuts", "0" ).toInt() );
	connect( m_onlyChangedCheck, &QCheckBox::toggled, this, [this]( bool checked ) {
		ConfigManager::inst()->setValue( "ui", "onlychangedshortcuts",
			checked ? QStringLiteral( "1" ) : QStringLiteral( "0" ) );
		applyFilter();
	} );
	appBtnLayout->addWidget( m_onlyChangedCheck );
	auto* appHint = new QLabel(
		tr( "Double-click a shortcut to re-bind it. Windows that are not open yet "
			"add their shortcuts after they have been shown once." ), appGroup );
	appHint->setWordWrap( true );
	appBtnLayout->addWidget( appHint, 1 );
	auto* resetBtn = new QPushButton( tr( "Reset to default" ), appGroup );
	connect( resetBtn, &QPushButton::clicked,
		this, &ShortcutsDialog::onResetAppShortcut );
	appBtnLayout->addWidget( resetBtn );
	auto* resetAllBtn = new QPushButton( tr( "Reset all" ), appGroup );
	connect( resetAllBtn, &QPushButton::clicked,
		this, &ShortcutsDialog::onResetAllAppShortcuts );
	appBtnLayout->addWidget( resetAllBtn );
	appLayout->addLayout( appBtnLayout );

	mainLayout->addWidget( appGroup, 2 );

	auto* closeBtn = new QPushButton( tr( "Close" ), this );
	closeBtn->setDefault( true );
	connect( closeBtn, &QPushButton::clicked, this, &QDialog::accept );
	mainLayout->addWidget( closeBtn );
}


void ShortcutsDialog::showEvent( QShowEvent* event )
{
	QDialog::showEvent( event );
	rebuildControlList();
	rebuildAppList();
}


void ShortcutsDialog::rebuildControlList()
{
	m_controlTree->clear();

	// merge registered live targets with stored bindings (a binding may
	// outlive its widget, e.g. after closing a plugin window)
	QHash<QString, QPair<QString, ControlShortcuts::Binding>> rows;
	for( const auto& t : controlShortcuts()->registeredTargets() )
	{
		rows.insert( t.id, { t.label, {} } );
	}
	for( const auto& pair : controlShortcuts()->allBindings() )
	{
		// merge a stored binding onto its live target row even when the
		// stored id is stale (v15.4.0 ids, reparented controls)
		QString key = pair.first;
		if( QWidget* w = controlShortcuts()->widgetForId( pair.first ) )
		{
			const QString liveId = controlShortcuts()->targetIdFor( w );
			if( !liveId.isEmpty() ) { key = liveId; }
		}
		auto it = rows.find( key );
		if( it != rows.end() )
		{
			it.value().second = pair.second;
		}
		else
		{
			rows.insert( key, { pair.second.label, pair.second } );
		}
	}

	static const char* modeNames[] = {
		QT_TR_NOOP( "sequential" ), QT_TR_NOOP( "random" ), QT_TR_NOOP( "reverse" )
	};

	for( auto it = rows.constBegin(); it != rows.constEnd(); ++it )
	{
		const QString& id = it.key();
		const QString& label = it->first;
		const auto& binding = it->second;

		// list only controls that actually have a custom shortcut bound
		if( binding.keySequence.isEmpty() ) { continue; }

		auto* item = new QTreeWidgetItem( m_controlTree );
		item->setText( 0, label.isEmpty() ? id : label );
		item->setToolTip( 0, label.isEmpty() ? id : label );
		item->setText( 1, binding.keySequence.isEmpty()
			? QStringLiteral( "—" ) : binding.keySequence );
		if( !binding.values.isEmpty() )
		{
			const int mode = qBound( 0, static_cast<int>( binding.mode ), 2 );
			item->setText( 2, tr( "%1 steps · %2" )
				.arg( binding.values.size() )
				.arg( tr( modeNames[mode] ) ) );
		}
		else
		{
			item->setText( 2, QString() );
		}
		item->setData( 0, Qt::UserRole, id );
	}
	applyFilter();
}


void ShortcutsDialog::rebuildAppList()
{
	m_appTree->setSortingEnabled( false );
	m_appTree->clear();

	const auto entries = appShortcuts()->scan();
	for( const auto& e : entries )
	{
		// skip separators (e.g. the "—" placeholder for actions without a key)
		if( e.action != nullptr && e.action->isSeparator() ) { continue; }

		auto* item = new QTreeWidgetItem( m_appTree );
		item->setText( 0, e.title.isEmpty() ? e.id : e.title );
		item->setText( 1, e.owner );
		item->setText( 3, e.defaultKey.isEmpty() ? QStringLiteral( "—" ) : e.defaultKey );

		QString keyText;
		if( e.overrideKey == AppShortcuts::kDisabled )
		{
			keyText = tr( "Disabled" );
		}
		else if( !e.overrideKey.isEmpty() )
		{
			keyText = e.overrideKey;
		}
		else
		{
			keyText = e.defaultKey.isEmpty() ? QStringLiteral( "—" ) : e.defaultKey;
		}
		item->setText( 2, keyText );

		item->setData( 0, Qt::UserRole, e.id );
		item->setData( 2, Qt::UserRole, e.effectiveKey );
		item->setData( 3, Qt::UserRole, !e.overrideKey.isEmpty() );
		item->setToolTip( 2, tr( "Default: %1" ).arg(
			e.defaultKey.isEmpty() ? tr( "none" ) : e.defaultKey ) );

		if( !e.overrideKey.isEmpty() )
		{
			QFont f = item->font( 0 );
			f.setBold( true );
			for( int c = 0; c < 4; ++c ) { item->setFont( c, f ); }
		}
	}
	m_appTree->setSortingEnabled( true );
	applyFilter();
}


void ShortcutsDialog::editControlTarget( const QString& targetId )
{
	if( QWidget* w = controlShortcuts()->widgetForId( targetId ) )
	{
		ControlShortcutDialog dlg( w, this );
		dlg.exec();
	}
	else
	{
		ControlShortcutDialog dlg( targetId, this );
		dlg.exec();
	}
	rebuildControlList();
}


void ShortcutsDialog::editAppEntry( const QString& entryId )
{
	const auto e = appShortcuts()->entryFor( entryId );
	if( e.id.isEmpty() ) { return; }

	AppShortcutEditDialog dlg( e.title, e.effectiveKey, !e.overrideKey.isEmpty(), this );
	if( dlg.exec() != QDialog::Accepted ) { return; }

	const QString key = dlg.resultKey();
	if( !key.isEmpty() && key != AppShortcuts::kDisabled )
	{
		if( auto conflict = appShortcuts()->findShortcutConflict( key, entryId ) )
		{
			const QString consequence = conflict->controlShortcut
				? tr( "The other shortcut will be removed." )
				: tr( "The other shortcut will be disabled (it can be reset later)." );
			const auto answer = QMessageBox::question( this, tr( "Shortcut conflict" ),
				tr( "This key combination is already used by “%1”.\n\nTake it over? %2" )
					.arg( conflict->description, consequence ),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No );
			if( answer != QMessageBox::Yes ) { return; }
			appShortcuts()->resolveShortcutConflict( *conflict );
		}
	}

	appShortcuts()->setOverride( entryId, key );
	rebuildAppList();
	rebuildControlList();
}


void ShortcutsDialog::onControlItemActivated( QTreeWidgetItem* item, int )
{
	if( item == nullptr ) { return; }
	editControlTarget( item->data( 0, Qt::UserRole ).toString() );
}


void ShortcutsDialog::onAppItemActivated( QTreeWidgetItem* item, int )
{
	if( item == nullptr ) { return; }
	editAppEntry( item->data( 0, Qt::UserRole ).toString() );
}


void ShortcutsDialog::onRemoveControlShortcut()
{
	auto* item = m_controlTree->currentItem();
	if( item == nullptr ) { return; }
	controlShortcuts()->removeBindingForId( item->data( 0, Qt::UserRole ).toString() );
	rebuildControlList();
}


void ShortcutsDialog::onResetAppShortcut()
{
	auto* item = m_appTree->currentItem();
	if( item == nullptr ) { return; }
	appShortcuts()->setOverride( item->data( 0, Qt::UserRole ).toString(), QString() );
	rebuildAppList();
}


void ShortcutsDialog::onResetAllAppShortcuts()
{
	appShortcuts()->resetAllOverrides();
	rebuildAppList();
}


void ShortcutsDialog::onFilterChanged( const QString& )
{
	applyFilter();
}


void ShortcutsDialog::applyFilter()
{
	const QString needle = m_filterEdit->text().trimmed();
	auto apply = [this, &needle]( QTreeWidget* tree, bool hideUnbound ) {
		for( int i = 0; i < tree->topLevelItemCount(); ++i )
		{
			auto* item = tree->topLevelItem( i );
			bool match = needle.isEmpty()
				|| item->text( 0 ).contains( needle, Qt::CaseInsensitive )
				|| item->text( 1 ).contains( needle, Qt::CaseInsensitive )
				|| item->text( 2 ).contains( needle, Qt::CaseInsensitive )
				|| item->text( 3 ).contains( needle, Qt::CaseInsensitive );
			if( hideUnbound && item->data( 2, Qt::UserRole ).toString().isEmpty() )
			{
				match = false;
			}
			if( m_onlyChangedCheck != nullptr && m_onlyChangedCheck->isChecked()
				&& !item->data( 3, Qt::UserRole ).toBool() )
			{
				match = false;
			}
			item->setHidden( !match );
		}
	};
	apply( m_controlTree, false );
	apply( m_appTree, m_hideUnboundCheck != nullptr && m_hideUnboundCheck->isChecked() );
}


} // namespace lmms::gui
