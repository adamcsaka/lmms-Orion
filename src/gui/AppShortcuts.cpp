/*
 * AppShortcuts.cpp - re-bindable application shortcuts (QAction / QShortcut)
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

#include "AppShortcuts.h"

#include <QAction>
#include <QApplication>
#include <QKeySequence>
#include <QSet>
#include <QShortcut>
#include <QWidget>

#include "ConfigManager.h"
#include "ControlShortcuts.h"


namespace lmms::gui
{


const QString AppShortcuts::kDisabled = QStringLiteral( "None" );


AppShortcuts* AppShortcuts::instance()
{
	static AppShortcuts inst;
	return &inst;
}


AppShortcuts::AppShortcuts( QObject* parent ) :
	QObject( parent )
{
	loadOverrides();
	// Re-apply overrides whenever a widget/window is shown or polished,
	// so lazily created dialogs get their shortcuts too.
	qApp->installEventFilter( this );
}


bool AppShortcuts::eventFilter( QObject* watched, QEvent* event )
{
	const auto type = event->type();
	if( type == QEvent::Show || type == QEvent::Polish )
	{
		if( auto* w = qobject_cast<QWidget*>( watched ) )
		{
			applyTo( w );
		}
	}
	return QObject::eventFilter( watched, event );
}


// ------------------------------------------------------------------
// scanning
// ------------------------------------------------------------------

static QString cleanActionText( const QString& text )
{
	QString s = text;
	s.remove( QLatin1Char( '&' ) );
	s.replace( QLatin1Char( '\t' ), QLatin1Char( ' ' ) );
	s = s.trimmed();
	return s;
}


static QString widgetPathId( QWidget* w )
{
	if( w == nullptr ) { return QString(); }
	return controlShortcuts()->targetIdFor( w );
}


AppShortcuts::Entry AppShortcuts::makeEntry( QAction* action,
	QSet<QString>& usedIds ) const
{
	Entry e;
	e.kind = QStringLiteral( "action" );
	e.action = action;

	QString base = action->objectName();
	if( base.isEmpty() ) { base = cleanActionText( action->text() ); }
	if( base.isEmpty() ) { base = QStringLiteral( "action" ); }

	const QString path = widgetPathId( action->parentWidget() );
	e.id = path.isEmpty() ? base : path + QLatin1Char( '/' ) + base;

	// disambiguate duplicate ids within one scan
	QString id = e.id;
	for( int n = 2; usedIds.contains( id ); ++n )
	{
		id = e.id + QStringLiteral( "[%1]" ).arg( n );
	}
	usedIds.insert( id );
	e.id = id;

	e.title = cleanActionText( action->text() );
	if( e.title.isEmpty() ) { e.title = action->objectName(); }

	if( auto* pw = action->parentWidget() )
	{
		while( pw->parentWidget() != nullptr ) { pw = pw->parentWidget(); }
		e.owner = pw->windowTitle();
	}

	const auto it = m_records.constFind( e.id );
	if( it != m_records.constEnd() )
	{
		e.defaultKey = it->first;
		e.overrideKey = it->second;
	}
	else
	{
		// first time we see this shortcut: learn the built-in key
		e.defaultKey = action->shortcut().toString();
	}

	e.effectiveKey = e.overrideKey.isEmpty() ? e.defaultKey
		: ( e.overrideKey == kDisabled ? QString() : e.overrideKey );
	return e;
}


AppShortcuts::Entry AppShortcuts::makeEntry( QShortcut* shortcut,
	QSet<QString>& usedIds ) const
{
	Entry e;
	e.kind = QStringLiteral( "shortcut" );
	e.shortcutObj = shortcut;

	// NB: QShortcut::parentWidget() is a static_cast of parent() in Qt6 -
	// it is NOT safe for shortcuts whose parent is not a QWidget (e.g.
	// application-level QShortcuts parented to QCoreApplication). Always
	// resolve through qobject_cast instead.
	QWidget* sw = qobject_cast<QWidget*>( shortcut->parent() );

	QString base = shortcut->objectName();
	if( base.isEmpty() && sw != nullptr )
	{
		// fall back to the owner widget's name
		base = sw->objectName();
		if( base.isEmpty() )
		{
			base = QString::fromLatin1( sw->metaObject()->className() );
		}
	}
	if( base.isEmpty() ) { base = QStringLiteral( "shortcut" ); }

	const QString path = widgetPathId( sw );
	e.id = path.isEmpty() ? base : path + QLatin1Char( '/' ) + base;

	QString id = e.id;
	for( int n = 2; usedIds.contains( id ); ++n )
	{
		id = e.id + QStringLiteral( "[%1]" ).arg( n );
	}
	usedIds.insert( id );
	e.id = id;

	e.title = sw != nullptr ? sw->windowTitle() : QString();
	if( e.title.isEmpty() && sw != nullptr )
	{
		e.title = QString::fromLatin1( sw->metaObject()->className() );
	}
	if( sw != nullptr )
	{
		QWidget* pw = sw;
		while( pw->parentWidget() != nullptr ) { pw = pw->parentWidget(); }
		e.owner = pw->windowTitle();
	}

	const auto it = m_records.constFind( e.id );
	if( it != m_records.constEnd() )
	{
		e.defaultKey = it->first;
		e.overrideKey = it->second;
	}
	else
	{
		e.defaultKey = shortcut->key().toString();
	}

	e.effectiveKey = e.overrideKey.isEmpty() ? e.defaultKey
		: ( e.overrideKey == kDisabled ? QString() : e.overrideKey );
	return e;
}


QList<AppShortcuts::Entry> AppShortcuts::scan()
{
	QList<Entry> out;
	QSet<QString> usedIds;

	for( auto* top : qApp->topLevelWidgets() )
	{
		applyTo( top );
	}

	for( auto* a : qApp->findChildren<QAction*>() )
	{
		out << makeEntry( a, usedIds );
	}
	for( auto* sc : qApp->findChildren<QShortcut*>() )
	{
		// per-control value shortcuts are managed by ControlShortcuts
		if( sc->property( "lmms.controlShortcut" ).toBool() ) { continue; }
		out << makeEntry( sc, usedIds );
	}
	return out;
}


void AppShortcuts::applyTo( QWidget* root )
{
	if( root == nullptr ) { return; }

	QSet<QString> usedIds;
	for( auto* a : root->findChildren<QAction*>() )
	{
		Entry e = makeEntry( a, usedIds );
		// persist freshly learned defaults
		if( !m_records.contains( e.id ) )
		{
			m_records.insert( e.id, { e.defaultKey, QString() } );
		}
		applyEntry( e );
	}
	for( auto* sc : root->findChildren<QShortcut*>() )
	{
		if( sc->property( "lmms.controlShortcut" ).toBool() ) { continue; }
		Entry e = makeEntry( sc, usedIds );
		if( !m_records.contains( e.id ) )
		{
			m_records.insert( e.id, { e.defaultKey, QString() } );
		}
		applyEntry( e );
	}
}


void AppShortcuts::applyEntry( const Entry& e ) const
{
	QString want = e.effectiveKey;
	// normalize through QKeySequence so equivalent spellings compare equal
	const QKeySequence wantKs( want );

	if( e.action != nullptr )
	{
		if( e.action->shortcut() == wantKs ) { return; }
		e.action->setShortcut( wantKs );
	}
	else if( e.shortcutObj != nullptr )
	{
		if( e.shortcutObj->key() == wantKs ) { return; }
		e.shortcutObj->setKey( wantKs );
	}
}


// ------------------------------------------------------------------
// overrides
// ------------------------------------------------------------------

AppShortcuts::Entry AppShortcuts::entryFor( const QString& id ) const
{
	// rescan is needed because entries hold live pointers; scan() is
	// non-const so duplicate the lookup logic here via const_cast-free path:
	// callers should use scan() when they need entries. This convenience
	// method performs a light-weight lookup on demand.
	// NB: must cover the same scope as scan() (all app children, not just
	// top-level widget subtrees) or entries found by scan() become
	// uneditable.
	QSet<QString> tmp;
	for( auto* a : qApp->findChildren<QAction*>() )
	{
		Entry e = makeEntry( a, tmp );
		if( e.id == id ) { return e; }
	}
	for( auto* sc : qApp->findChildren<QShortcut*>() )
	{
		if( sc->property( "lmms.controlShortcut" ).toBool() ) { continue; }
		Entry e = makeEntry( sc, tmp );
		if( e.id == id ) { return e; }
	}
	return Entry{};
}


bool AppShortcuts::setOverride( const QString& id, const QString& keySequence )
{
	Entry e = entryFor( id );
	if( e.id.isEmpty() ) { return false; }

	QString overrideKey;
	if( !keySequence.isEmpty() )
	{
		overrideKey = keySequence;
	}

	m_records.insert( id, { e.defaultKey, overrideKey } );
	saveOverrides();

	e.overrideKey = overrideKey;
	e.effectiveKey = overrideKey.isEmpty() ? e.defaultKey
		: ( overrideKey == kDisabled ? QString() : overrideKey );
	applyEntry( e );
	return true;
}


bool AppShortcuts::isKeyUsed( const QString& keySequence,
	const QString& exceptId ) const
{
	if( keySequence.isEmpty() ) { return false; }
	const QKeySequence want( keySequence );
	if( want.isEmpty() ) { return false; }

	// compare against live application shortcuts - scan the whole
	// application object tree, not just top-level widget subtrees,
	// so shortcuts parented to non-widget objects are covered too
	QSet<QString> tmp;
	for( auto* a : qApp->findChildren<QAction*>() )
	{
		if( a->shortcut() == want )
		{
			Entry e = makeEntry( a, tmp );
			if( e.id != exceptId ) { return true; }
		}
	}
	for( auto* sc : qApp->findChildren<QShortcut*>() )
	{
		if( sc->property( "lmms.controlShortcut" ).toBool() ) { continue; }
		if( sc->key() == want )
		{
			Entry e = makeEntry( sc, tmp );
			if( e.id != exceptId ) { return true; }
		}
	}

	// also check per-control value shortcuts
	for( const auto& pair : controlShortcuts()->allBindings() )
	{
		if( pair.first != exceptId && QKeySequence( pair.second.keySequence ) == want )
		{
			return true;
		}
	}
	return false;
}


QString AppShortcuts::keyConflictLabel( const QString& keySequence,
	const QString& exceptId ) const
{
	for( const auto& pair : controlShortcuts()->allBindings() )
	{
		if( pair.first != exceptId
			&& QKeySequence( pair.second.keySequence ) == QKeySequence( keySequence ) )
		{
			return pair.second.label.isEmpty()
				? tr( "another control" ) : pair.second.label;
		}
	}
	return QString();
}


QString AppShortcuts::keyConflictDescription( const QString& keySequence,
	const QString& exceptId ) const
{
	if( !isKeyUsed( keySequence, exceptId ) ) { return QString(); }

	const QKeySequence want( keySequence );
	QSet<QString> tmp;
	for( auto* a : qApp->findChildren<QAction*>() )
	{
		if( a->shortcut() == want )
		{
			Entry e = makeEntry( a, tmp );
			if( e.id != exceptId )
			{
				return e.title.isEmpty() ? e.owner : e.title;
			}
		}
	}
	for( auto* sc : qApp->findChildren<QShortcut*>() )
	{
		if( sc->property( "lmms.controlShortcut" ).toBool() ) { continue; }
		if( sc->key() == want )
		{
			Entry e = makeEntry( sc, tmp );
			if( e.id != exceptId )
			{
				return e.title.isEmpty() ? e.owner : e.title;
			}
		}
	}
	const QString controlLabel = keyConflictLabel( keySequence, exceptId );
	return controlLabel.isEmpty() ? tr( "another shortcut" ) : controlLabel;
}


// ------------------------------------------------------------------
// persistence
// ------------------------------------------------------------------

void AppShortcuts::loadOverrides()
{
	const QString data = ConfigManager::inst()->value( "appshortcuts", "overrides" );
	for( const QString& line : data.split( '\n', Qt::SkipEmptyParts ) )
	{
		const QStringList f = line.split( '\t' );
		if( f.size() >= 3 )
		{
			m_records.insert( f[0], { f[1], f[2] } );
		}
	}
}


void AppShortcuts::saveOverrides() const
{
	QStringList lines;
	for( auto it = m_records.constBegin(); it != m_records.constEnd(); ++it )
	{
		lines << it.key() + QLatin1Char( '\t' ) + it->first + QLatin1Char( '\t' ) + it->second;
	}
	ConfigManager::inst()->setValue( "appshortcuts", "overrides", lines.join( '\n' ) );
	ConfigManager::inst()->saveConfigFile();
}


} // namespace lmms::gui
