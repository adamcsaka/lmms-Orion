/*
 * EffectRackView.cpp - view for effectChain model
 *
 * Copyright (c) 2006-2007 Danny McRae <khjklujn@netscape.net>
 * Copyright (c) 2008-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include "EffectRackView.h"

#include <algorithm>

#include <QApplication>
#include <QAction>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QClipboard>
#include <QMimeData>
#include <QDomDocument>
#include <QKeyEvent>
#include <QFile>
#include <QHash>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QTextStream>

#include "AppShortcuts.h"
#include "CaptionMenu.h"
#include "ConfigManager.h"
#include "ControlShortcuts.h"
#include "Controller.h"
#include "ControllerConnection.h"
#include "EffectControls.h"
#include "EffectControlDialog.h"
#include "LfoController.h"
#include "FileDialog.h"
#include "embed.h"
#include "DeprecationHelper.h"
#include "EffectSelectDialog.h"
#include "EffectView.h"
#include "GroupBox.h"
#include "Song.h"
#include "ProjectJournal.h"
#include "TextFloat.h"


namespace lmms::gui
{

namespace
{

//! Relative widget path using the same naming rules as
//! ControlShortcuts::targetIdFor(), but stopping at (and excluding) root.
QString relativeWidgetPath( QWidget* w, QWidget* root )
{
	QStringList parts;
	for( QWidget* cur = w; cur != nullptr && cur != root; cur = cur->parentWidget() )
	{
		QString name = cur->objectName();
		if( name.isEmpty() )
		{
			name = QString::fromLatin1( cur->metaObject()->className() );
			if( QWidget* p = cur->parentWidget() )
			{
				int idx = 0;
				const auto children = p->findChildren<QWidget*>( QString(), Qt::FindDirectChildrenOnly );
				for( QWidget* sibling : children )
				{
					if( sibling == cur ) { break; }
					if( sibling->metaObject()->className() == cur->metaObject()->className() )
					{
						++idx;
					}
				}
				name += QStringLiteral( "[%1]" ).arg( idx );
			}
		}
		parts.prepend( name );
	}
	return parts.join( QLatin1Char( '/' ) );
}


QWidget* findWidgetByRelativePath( QWidget* root, const QString& path )
{
	if( root == nullptr || path.isEmpty() ) { return nullptr; }
	const auto children = root->findChildren<QWidget*>();
	for( QWidget* w : children )
	{
		if( relativeWidgetPath( w, root ) == path ) { return w; }
	}
	return nullptr;
}


void saveShortcutsForEffect( QDomDocument& doc, QDomElement& shortcutsNode,
	int effectIndex, EffectView* view )
{
	if( view == nullptr || view->controlView() == nullptr ) { return; }
	QWidget* root = view->controlView();
	const auto children = root->findChildren<QWidget*>();
	for( QWidget* w : children )
	{
		ControlShortcuts::Binding binding;
		if( !controlShortcuts()->bindingFor( w, &binding ) ) { continue; }
		if( binding.keySequence.isEmpty() ) { continue; }

		QDomElement se = doc.createElement( "shortcut" );
		se.setAttribute( "effect", effectIndex );
		se.setAttribute( "path", relativeWidgetPath( w, root ) );
		se.setAttribute( "key", binding.keySequence );
		se.setAttribute( "mode", static_cast<int>( binding.mode ) );
		se.setAttribute( "activates", binding.activatesWidget ? 1 : 0 );
		se.setAttribute( "label", binding.label );
		QStringList values;
		for( float v : binding.values ) { values << QString::number( v, 'g', 9 ); }
		se.setAttribute( "values", values.join( ',' ) );
		shortcutsNode.appendChild( se );
	}
}


//! All <connection> elements below \a scope, including nested ones.
QList<QDomElement> connectionElements( const QDomElement& scope )
{
	QList<QDomElement> connections;
	const QDomNodeList list = scope.elementsByTagName( "connection" );
	for( int i = 0; i < list.size(); ++i )
	{
		connections.append( list.item( i ).toElement() );
	}
	return connections;
}


//! Rewrites the controller ids of every connection child using \a idMap.
//! Children whose id is not in the map are dropped; empty connections are
//! removed as well.
void remapConnectionIds( const QDomElement& scope, const QHash<int, int>& idMap )
{
	for( QDomElement connection : connectionElements( scope ) )
	{
		QList<QDomElement> children;
		for( QDomElement child = connection.firstChildElement(); !child.isNull(); child = child.nextSiblingElement() )
		{
			children.append( child );
		}
		for( QDomElement child : children )
		{
			if( !child.hasAttribute( "id" ) ) { continue; }
			const int id = child.attribute( "id" ).toInt();
			if( idMap.contains( id ) )
			{
				child.setAttribute( "id", idMap.value( id ) );
			}
			else
			{
				connection.removeChild( child );
			}
		}
		if( connection.firstChildElement().isNull() && connection.parentNode().isElement() )
		{
			connection.parentNode().removeChild( connection );
		}
	}
}


void collectControllers( AutomatableModel* model, QList<Controller*>& out,
	QList<AutomatableModel*>& visited )
{
	if( model == nullptr || visited.contains( model ) ) { return; }
	visited.append( model );

	ControllerConnection* connection = model->controllerConnection();
	if( connection == nullptr ) { return; }

	Controller* controller = connection->getController();
	if( controller != nullptr && controller->type() != Controller::ControllerType::Dummy
		&& !out.contains( controller ) )
	{
		out.append( controller );
		for( AutomatableModel* child : controller->findChildren<AutomatableModel*>() )
		{
			collectControllers( child, out, visited );
		}
	}

	// Shaping parameters are models too: a controller may be attached to them
	// (nested modulation at any depth).
	for( FloatModel* shaping : { connection->modAmountModel(), connection->modPhaseModel(),
		connection->modSpeedModel(), connection->modBaseModel() } )
	{
		collectControllers( shaping, out, visited );
	}
}


//! Controllers reachable from \a model, including nested modulation levels.
QList<Controller*> controllersForModel( AutomatableModel* model )
{
	QList<Controller*> out;
	QList<AutomatableModel*> visited;
	collectControllers( model, out, visited );
	return out;
}

} // namespace

EffectRackView::EffectRackView( EffectChain* model, QWidget* parent ) :
	QWidget( parent ),
	ModelView( nullptr, this )
{
	auto mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(5, 5, 5, 5);

	m_effectsGroupBox = new GroupBox( tr( "EFFECTS CHAIN" ) );
	mainLayout->addWidget( m_effectsGroupBox );

	auto effectsLayout = new QVBoxLayout(m_effectsGroupBox);
	effectsLayout->setSpacing( 0 );
	effectsLayout->setContentsMargins( 2, m_effectsGroupBox->titleBarHeight() + 2, 2, 2 );

	m_scrollArea = new QScrollArea;
	m_scrollArea->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOn );
	m_scrollArea->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_scrollArea->setPalette( QApplication::palette( m_scrollArea ) );
	m_scrollArea->setFrameStyle( QFrame::NoFrame );
	m_scrollArea->setWidget( new QWidget );

	effectsLayout->addWidget( m_scrollArea );

	auto btnLayout = new QHBoxLayout;
	btnLayout->setSpacing( 2 );
	btnLayout->setContentsMargins( 0, 0, 0, 0 );

	auto addButton = new QPushButton;
	addButton->setText( tr( "Add effect" ) );
	addButton->setFocusPolicy(Qt::NoFocus);
	connect( addButton, SIGNAL(clicked()), this, SLOT(addEffect()));
	btnLayout->addWidget( addButton );

	auto saveButton = new QPushButton;
	saveButton->setText( tr( "Save FX" ) );
	saveButton->setToolTip( tr( "Save effect group/chain to file" ) );
	saveButton->setFocusPolicy(Qt::NoFocus);
	connect( saveButton, SIGNAL(clicked()), this, SLOT(saveEffectChain()));
	btnLayout->addWidget( saveButton );

	auto loadButton = new QPushButton;
	loadButton->setText( tr( "Load FX" ) );
	loadButton->setToolTip( tr( "Load effect group/chain from file" ) );
	loadButton->setFocusPolicy(Qt::NoFocus);
	connect( loadButton, SIGNAL(clicked()), this, SLOT(loadEffectChain()));
	btnLayout->addWidget( loadButton );

	auto randomizeButton = new QPushButton;
	randomizeButton->setText( tr( "Random FX" ) );
	randomizeButton->setToolTip( tr( "Generate and randomize effects in this rack (specify count)" ) );
	randomizeButton->setFocusPolicy(Qt::NoFocus);
	connect( randomizeButton, SIGNAL(clicked()), this, SLOT(randomizeEffects()));
	btnLayout->addWidget( randomizeButton );

	effectsLayout->addLayout( btnLayout );

	m_lastY = 0;

	setModel( model );
}



EffectRackView::~EffectRackView()
{
	clearViews();
}





void EffectRackView::clearViews()
{
	while( m_effectViews.size() )
	{
		EffectView * e = m_effectViews[m_effectViews.size() - 1];
		m_effectViews.pop_back();
		delete e;
	}
}




void EffectRackView::moveUp( EffectView* view )
{
	if (fxChain()) { fxChain()->addJournalCheckPoint(); }
	fxChain()->moveUp( view->effect() );
	if( view != m_effectViews.first() )
	{
		int i = 0;
		for( QVector<EffectView *>::Iterator it = m_effectViews.begin(); 
					it != m_effectViews.end(); it++, i++ )
		{
			if( *it == view )
			{
				break;
			}
		}

		EffectView * temp = m_effectViews[ i - 1 ];

		m_effectViews[i - 1] = view;
		m_effectViews[i] = temp;

		update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}
	}
}




void EffectRackView::moveDown( EffectView* view )
{
	if( view != m_effectViews.last() )
	{
		// moving next effect up is the same
		moveUp( *( std::find( m_effectViews.begin(), m_effectViews.end(), view ) + 1 ) );
	}
}




void EffectRackView::deletePlugin( EffectView* view )
{
	if (fxChain()) { fxChain()->addJournalCheckPoint(); }
	Effect * e = view->effect();
	m_effectViews.erase( std::find( m_effectViews.begin(), m_effectViews.end(), view ) );
	delete view;
	fxChain()->removeEffect( e );
	e->deleteLater();
	update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}
}




void EffectRackView::update()
{
	QWidget * w = m_scrollArea->widget();
	QVector<bool> view_map( qMax<int>( fxChain()->m_effects.size(),
						m_effectViews.size() ), false );

	for (const auto& effect : fxChain()->m_effects)
	{
		int i = 0;
		for (const auto& effectView : m_effectViews)
		{
			if (effectView->model() == effect)
			{
				view_map[i] = true;
				break;
			}
			++i;
		}
		if( i >= m_effectViews.size() )
		{
			auto view = new EffectView(effect, w);
			connect(view, &EffectView::movedUp, this, &EffectRackView::moveUp);
			connect(view, &EffectView::movedDown, this, &EffectRackView::moveDown);
			connect(view, &EffectView::deletedPlugin, this, &EffectRackView::deletePlugin, Qt::QueuedConnection);
			connect(view, &EffectView::pasteEffectRequested, this, &EffectRackView::pasteEffect);

			QAction* moveUpAction = new QAction(view);
			moveUpAction->setShortcut(keySequence(Qt::Key_Up, Qt::AltModifier));
			moveUpAction->setShortcutContext(Qt::WidgetShortcut);
			connect(moveUpAction, &QAction::triggered, view, &EffectView::moveUp);
			view->addAction(moveUpAction);

			QAction* moveDownAction = new QAction(view);
			moveDownAction->setShortcut(keySequence(Qt::Key_Down, Qt::AltModifier));
			moveDownAction->setShortcutContext(Qt::WidgetShortcut);
			connect(moveDownAction, &QAction::triggered, view, &EffectView::moveDown);
			view->addAction(moveDownAction);

			view->show();
			m_effectViews.append( view );
			if( i < view_map.size() )
			{
				view_map[i] = true;
			}
			else
			{
				view_map.append( true );
			}

		}
	}

	int i = 0, nView = 0;

	const int EffectViewMargin = 3;
	m_lastY = EffectViewMargin;

	for( QVector<EffectView *>::Iterator it = m_effectViews.begin(); 
					it != m_effectViews.end(); i++ )
	{
		if( i < view_map.size() && view_map[i] == false )
		{
			delete m_effectViews[nView];
			it = m_effectViews.erase( it );
		}
		else
		{
			( *it )->move( EffectViewMargin, m_lastY );
			m_lastY += ( *it )->height();
			++nView;
			++it;
		}
	}

	w->setFixedSize(EffectView::DEFAULT_WIDTH + 2 * EffectViewMargin, m_lastY);

	QWidget::update();
}




void EffectRackView::addEffect()
{
	EffectSelectDialog esd( this );
	esd.exec();

	if( esd.result() == QDialog::Rejected )
	{
		return;
	}

	Effect * fx = esd.instantiateSelectedPlugin( fxChain() );

	fxChain()->addJournalCheckPoint();
	fxChain()->appendEffect( fx );
	update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	// Find the effectView, and show the controls
	for (const auto& effectView : m_effectViews)
	{
		if (effectView->effect() == fx)
		{
			effectView->editControls();
			break;
		}
	}


}




void EffectRackView::modelChanged()
{
	//clearViews();
	m_effectsGroupBox->setModel( &fxChain()->m_enabledModel );
	connect( fxChain(), SIGNAL(aboutToClear()), this, SLOT(clearViews()));
	update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}
}




QSize EffectRackView::sizeHint() const
{
	// Use the formula from InstrumentTrackWindow.cpp
	return QSize{EffectRackView::DEFAULT_WIDTH, 254 /* INSTRUMENT_HEIGHT */ - 4 - 1};
}

void EffectRackView::pasteEffect()
{
	if (!fxChain()) { return; }

	const auto clipboard = QApplication::clipboard();
	const auto mimeData = clipboard ? clipboard->mimeData() : nullptr;
	if (!mimeData || (!mimeData->hasFormat( "application/x-lmms-effect" ) && !mimeData->hasText()))
	{
		return;
	}

	QByteArray data = mimeData->hasFormat( "application/x-lmms-effect" )
		? mimeData->data( "application/x-lmms-effect" )
		: mimeData->text().toUtf8();

	QDomDocument doc;
	if (doc.setContent( data ))
	{
		QDomElement root = doc.documentElement();
		QDomElement effectData = root.firstChildElement( "effect" );
		if (!effectData.isNull())
		{
			const QString name = effectData.attribute( "name" );
			EffectKey key( effectData.elementsByTagName( "key" ).item( 0 ).toElement() );
			Effect* e = Effect::instantiate( name, fxChain(), &key );
			if (e != nullptr && e->isOkay())
			{
				fxChain()->addJournalCheckPoint();
				e->restoreState( effectData );
				fxChain()->appendEffect( e );
			}
		}
	}
}

void EffectRackView::keyPressEvent( QKeyEvent* event )
{
	if (event->matches( QKeySequence::Paste ))
	{
		pasteEffect();
		event->accept();
		return;
	}
	QWidget::keyPressEvent( event );
}

void EffectRackView::saveEffectChain()
{
	if (!fxChain()) { return; }
	QString fileName = FileDialog::getSaveFileName(
		this,
		tr("Save Effect Group"),
		ConfigManager::inst()->workingDir(),
		tr("LMMS Effect Chain (*.lmms-fxgroup *.xml);;All files (*.*)")
	);
	if (fileName.isEmpty()) { return; }
	if (!fileName.endsWith(".lmms-fxgroup", Qt::CaseInsensitive) && !fileName.endsWith(".xml", Qt::CaseInsensitive))
	{
		fileName += ".lmms-fxgroup";
	}

	QDomDocument doc("lmms-fxchain");
	QDomElement root = doc.createElement("lmms-effect-chain");
	root.setAttribute("version", "1.1");
	doc.appendChild(root);

	QDomElement fxElement = doc.createElement("effectchain");
	fxChain()->saveSettings(doc, fxElement);
	root.appendChild(fxElement);

	// Collect every controller reachable from this chain, including those
	// attached to the saved controllers' own shaping models (nested
	// modulation), and remap their connection ids to local indices (0..N-1).
	QDomElement controllersNode = doc.createElement("controllers");
	root.appendChild(controllersNode);
	QHash<int, int> controllerMap; // song controller index -> local index
	int nextLocal = 0;
	Song* song = Engine::getSong();
	if (song != nullptr)
	{
		const auto& songControllers = song->controllers();
		bool added = true;
		while (added)
		{
			added = false;
			for (const QDomElement& scope : { fxElement, controllersNode })
			{
				for (QDomElement connection : connectionElements(scope))
				{
					for (QDomElement child = connection.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
					{
						if (!child.hasAttribute("id")) { continue; }
						const int songIndex = child.attribute("id").toInt();
						if (controllerMap.contains(songIndex)) { continue; }
						if (songIndex < 0 || songIndex >= static_cast<int>(songControllers.size())) { continue; }
						Controller* controller = songControllers[songIndex];
						if (controller == nullptr || controller->type() != Controller::ControllerType::Lfo) { continue; }
						controllerMap.insert(songIndex, nextLocal++);
						controller->saveState(doc, controllersNode);
						added = true;
					}
				}
			}
		}
		// Includes the connections nested inside the saved controller states.
		remapConnectionIds(fxElement, controllerMap);
		remapConnectionIds(controllersNode, controllerMap);
	}

	// Save per-control keyboard shortcuts bound to the effects' control windows.
	QDomElement shortcutsNode = doc.createElement("shortcuts");
	root.appendChild(shortcutsNode);
	const auto& effects = fxChain()->effects();
	for (int i = 0; i < static_cast<int>(effects.size()); ++i)
	{
		EffectView* view = nullptr;
		for (EffectView* v : m_effectViews)
		{
			if (v != nullptr && v->effect() == effects[i]) { view = v; break; }
		}
		saveShortcutsForEffect(doc, shortcutsNode, i, view);
	}

	QFile file(fileName);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
	{
		QTextStream stream(&file);
		stream << doc.toString();
		file.close();
	}
}

void EffectRackView::loadEffectChain()
{
	if (!fxChain()) { return; }
	QString fileName = FileDialog::getOpenFileName(
		this,
		tr("Load Effect Group"),
		ConfigManager::inst()->workingDir(),
		tr("LMMS Effect Chain (*.lmms-fxgroup *.xml);;All files (*.*)")
	);
	if (fileName.isEmpty()) { return; }

	QFile file(fileName);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) { return; }

	QDomDocument doc;
	if (!doc.setContent(&file))
	{
		file.close();
		return;
	}
	file.close();

	QDomElement root = doc.documentElement();
	QDomElement fxElement;
	if (root.nodeName() == "effectchain")
	{
		fxElement = root;
	}
	else
	{
		fxElement = root.firstChildElement("effectchain");
	}
	if (fxElement.isNull()) { return; }

	const QDomElement controllersNode = root.firstChildElement("controllers");
	const QDomElement shortcutsNode = root.firstChildElement("shortcuts");

	bool append = false;
	if (!fxChain()->effects().empty())
	{
		QMessageBox box(this);
		box.setIcon(QMessageBox::Question);
		box.setWindowTitle(tr("Load FX"));
		box.setText(tr("How should the loaded effects be added to this rack?"));
		box.setInformativeText(tr("Append: keep the existing effects and add the loaded ones after them.\nReplace: clear all existing effects and keep only the loaded ones."));
		QPushButton* appendButton = box.addButton(tr("Append"), QMessageBox::AcceptRole);
		QPushButton* replaceButton = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
		QPushButton* cancelButton = box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(appendButton);
		box.exec();
		if (box.clickedButton() == cancelButton || box.clickedButton() == nullptr) { return; }
		append = box.clickedButton() == appendButton;
		Q_UNUSED(replaceButton)
	}

	Song* song = Engine::getSong();
	fxChain()->addJournalCheckPoint();

	if (!append)
	{
		// Remember the controllers used by the effects being removed (also
		// nested ones) so those that become orphaned can be cleaned up after
		// clearing the chain.
		QList<Controller*> oldControllers;
		for (Effect* effect : fxChain()->effects())
		{
			if (effect == nullptr || effect->controls() == nullptr) { continue; }
			for (AutomatableModel* model : effect->controls()->findChildren<AutomatableModel*>())
			{
				for (Controller* controller : controllersForModel(model))
				{
					if (!oldControllers.contains(controller)) { oldControllers.append(controller); }
				}
			}
		}

		fxChain()->clear();

		if (song != nullptr)
		{
			for (Controller* controller : oldControllers)
			{
				if (controller == nullptr || controller->connectionCount() != 0) { continue; }
				const auto& songControllers = song->controllers();
				if (std::find(songControllers.begin(), songControllers.end(), controller) != songControllers.end())
				{
					song->removeController(controller);
				}
			}
		}
	}

	// Recreate the package's controllers first. They are created bare, then
	// all connection ids are remapped, and only then are their states
	// restored: a controller may reference another one that appears later in
	// the package (nested modulation at any depth), and by restore time every
	// id already resolves.
	QHash<int, int> localToGlobal; // local index -> song controller index
	QList<QPair<Controller*, QDomElement>> createdControllers;
	if (song != nullptr && !controllersNode.isNull())
	{
		int localIndex = 0;
		for (QDomElement controllerElement = controllersNode.firstChildElement();
			!controllerElement.isNull(); controllerElement = controllerElement.nextSiblingElement())
		{
			const int type = controllerElement.attribute("type").toInt();
			if (type == static_cast<int>(Controller::ControllerType::Lfo))
			{
				Controller* controller = Controller::create(Controller::ControllerType::Lfo, song);
				if (controller != nullptr)
				{
					song->addController(controller);
					const auto& songControllers = song->controllers();
					const auto it = std::find(songControllers.begin(), songControllers.end(), controller);
					if (it != songControllers.end())
					{
						localToGlobal.insert(localIndex,
							static_cast<int>(std::distance(songControllers.begin(), it)));
					}
					createdControllers.append({ controller, controllerElement });
				}
			}
			++localIndex;
		}
	}

	// Rewrite connection ids in both the effect chain and the controller
	// states from package-local indices to the live indices.
	if (!controllersNode.isNull())
	{
		remapConnectionIds(fxElement, localToGlobal);
		remapConnectionIds(controllersNode, localToGlobal);
	}

	for (const auto& created : createdControllers)
	{
		created.first->restoreState(created.second);
	}

	const int baseIndex = append ? static_cast<int>(fxChain()->effects().size()) : 0;
	fxChain()->loadSettings(fxElement, append);
	update();

	// Restore the shortcuts onto the newly created live control widgets.
	if (!shortcutsNode.isNull())
	{
		const auto& effects = fxChain()->effects();
		bool skipAll = false;
		int failed = 0;
		for (QDomElement se = shortcutsNode.firstChildElement("shortcut");
			!se.isNull(); se = se.nextSiblingElement("shortcut"))
		{
			if (skipAll) { continue; }
			const int effectIndex = baseIndex + se.attribute("effect").toInt();
			if (effectIndex < 0 || effectIndex >= static_cast<int>(effects.size())) { ++failed; continue; }
			Effect* effect = effects[effectIndex];
			EffectView* view = nullptr;
			for (EffectView* v : m_effectViews)
			{
				if (v != nullptr && v->effect() == effect) { view = v; break; }
			}
			QWidget* rootWidget = view != nullptr ? view->controlView() : nullptr;
			QWidget* target = findWidgetByRelativePath(rootWidget, se.attribute("path"));
			if (target == nullptr) { ++failed; continue; }
			const QString key = se.attribute("key");
			if (key.isEmpty()) { continue; }

			QVector<float> values;
			for (const QString& s : se.attribute("values").split(',', Qt::SkipEmptyParts))
			{
				values.append(s.toFloat());
			}
			const auto mode = static_cast<ControlShortcuts::StepMode>(
				qBound(0, se.attribute("mode").toInt(), 2));

			auto tryAssign = [&]() {
				return controlShortcuts()->setBinding(target, key, values, mode);
			};

			bool ok = tryAssign();
			if (!ok)
			{
				const QString exceptId = controlShortcuts()->targetIdFor(target);
				if (auto conflict = appShortcuts()->findShortcutConflict(key, exceptId))
				{
					const QString consequence = conflict->controlShortcut
						? tr("The other shortcut will be removed.")
						: tr("The other shortcut will be disabled (it can be reset later).");
					const QString label = se.attribute("label").isEmpty()
						? se.attribute("path") : se.attribute("label");
					QMessageBox box(this);
					box.setIcon(QMessageBox::Question);
					box.setWindowTitle(tr("Shortcut conflict"));
					box.setText(tr("Shortcut %1 for \"%2\" is already used by \"%3\".")
						.arg(key, label, conflict->description));
					box.setInformativeText(tr("Take it over? %1").arg(consequence));
					QPushButton* takeButton = box.addButton(tr("Take over"), QMessageBox::AcceptRole);
					QPushButton* skipButton = box.addButton(tr("Skip"), QMessageBox::RejectRole);
					QPushButton* skipAllButton = box.addButton(tr("Skip all"), QMessageBox::DestructiveRole);
					box.setDefaultButton(skipButton);
					box.exec();
					if (box.clickedButton() == takeButton)
					{
						appShortcuts()->resolveShortcutConflict(*conflict);
						ok = tryAssign();
					}
					else if (box.clickedButton() == skipAllButton)
					{
						skipAll = true;
						continue;
					}
					else
					{
						continue;
					}
				}
			}
			if (!ok) { ++failed; }
		}
		if (failed > 0)
		{
			QMessageBox::information(this, tr("Load FX"),
				tr("%1 shortcut(s) could not be restored because the matching control was not found.").arg(failed));
		}
	}

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}
}

void EffectRackView::highlightEffect(Effect* effect)
{
	if (effect == nullptr) { return; }
	for (EffectView* view : m_effectViews)
	{
		if (view != nullptr && view->effect() == effect)
		{
			m_scrollArea->ensureWidgetVisible(view, 0, 20);
			view->highlight();
			return;
		}
	}
}

void EffectRackView::contextMenuEvent( QContextMenuEvent* event )
{
	QPointer<CaptionMenu> contextMenu = new CaptionMenu( tr( "Effects Chain" ), this );
	contextMenu->addAction( embed::getIconPixmap( "add" ), tr( "&Add effect" ), this, SLOT(addEffect()) );
	contextMenu->addAction( embed::getIconPixmap( "edit_paste" ), tr( "&Paste effect" ), this, SLOT(pasteEffect()), QKeySequence::Paste );
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "file_save" ), tr( "&Save effect group..." ), this, SLOT(saveEffectChain()) );
	contextMenu->addAction( embed::getIconPixmap( "file_open" ), tr( "&Load effect group..." ), this, SLOT(loadEffectChain()) );
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "arp_random" ), tr( "&Randomize effect rack..." ), this, SLOT(randomizeEffects()) );
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "cancel" ), tr( "&Clear all effects" ), this, [this]() {
		if (fxChain()) { fxChain()->addJournalCheckPoint(); fxChain()->clear(); update(); }
	} );
	contextMenu->exec( QCursor::pos() );
	delete contextMenu;
}

void EffectRackView::randomizeEffects()
{
	if (!fxChain()) { return; }

	int initialCount = ConfigManager::inst()->value("ui", "random_rack_effect_count", "3").toInt();
	if (initialCount < 1 || initialCount > 10) { initialCount = 3; }
	bool ok = false;
	int count = QInputDialog::getInt(
		this,
		tr("Randomize Effect Rack"),
		tr("Number of random effects to generate:"),
		initialCount, 1, 10, 1, &ok);
	if (!ok || count <= 0) { return; }
	ConfigManager::inst()->setValue("ui", "random_rack_effect_count", QString::number(count));

	const char* fxPlugins[] = {
		"amplifier", "bassbooster", "bitcrush", "crossovereq", "delay",
		"dispersion", "dualfilter", "dynamicsprocessor", "eq", "flanger",
		"frequencyshifter", "multitapecho", "reverbsc", "slewdistortion",
		"stereomatrix", "waveshaper"
	};
	const int numFx = sizeof(fxPlugins) / sizeof(fxPlugins[0]);

	fxChain()->addJournalCheckPoint();

	// Each effect parameter setValue() would push its own journal checkpoint;
	// suppress them so the whole rack randomization is a single undo step.
	auto* journal = Engine::projectJournal();
	const bool prevJournalling = journal ? journal->isJournalling() : true;
	if (journal) { journal->setJournalling(false); }

	fxChain()->clear();

	for (int i = 0; i < count; ++i)
	{
		const char* chosenFx = fxPlugins[rand() % numFx];
		Effect* e = Effect::instantiate(QString::fromUtf8(chosenFx), fxChain(), nullptr);
		if (e && e->isOkay())
		{
			fxChain()->appendEffect(e);
			const auto fxModels = e->findChildren<AutomatableModel*>();
			for (auto* fm_obj : fxModels)
			{
				if (auto fm = fm_obj->dynamicCast<FloatModel>())
				{
					float minVal = fm->minValue();
					float maxVal = fm->maxValue();
					if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
					{
						float r = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
						fm->setValue(minVal + r * (maxVal - minVal));
					}
				}
				else if (auto im = fm_obj->dynamicCast<IntModel>())
				{
					int minVal = im->minValue();
					int maxVal = im->maxValue();
					if (maxVal > minVal && (maxVal - minVal) <= 32)
					{
						im->setValue(minVal + (rand() % (maxVal - minVal + 1)));
					}
				}
			}
		}
	}

	update();

	if (journal) { journal->setJournalling(prevJournalling); }

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	TextFloat::displayMessage(
		tr("Effect Rack Randomized"),
		tr("Generated and randomized %1 effect(s)!").arg(count),
		embed::getIconPixmap("arp_random"),
		2500
	);
}


Effect* EffectRackView::addEffectWithKey(const QString& pluginName, const QString& keyName,
		const Plugin::Descriptor::SubPluginFeatures::Key::AttributeMap& attributes)
{
	if (!fxChain()) { return nullptr; }

	EffectKey key(nullptr, keyName, attributes);
	Effect* fx = Effect::instantiate(pluginName, fxChain(), &key);
	if (fx == nullptr || !fx->isOkay())
	{
		delete fx;
		return nullptr;
	}

	fxChain()->addJournalCheckPoint();
	fxChain()->appendEffect(fx);
	update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	for (const auto& effectView : m_effectViews)
	{
		if (effectView->effect() == fx)
		{
			effectView->editControls();
			break;
		}
	}

	return fx;
}


Effect* EffectRackView::addEffectByName(const QString& pluginName)
{
	if (!fxChain()) { return nullptr; }

	Effect* fx = Effect::instantiate(pluginName, fxChain(), nullptr);
	if (fx == nullptr || !fx->isOkay())
	{
		delete fx;
		return nullptr;
	}

	fxChain()->addJournalCheckPoint();
	fxChain()->appendEffect(fx);
	update();

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	for (const auto& effectView : m_effectViews)
	{
		if (effectView->effect() == fx)
		{
			effectView->editControls();
			break;
		}
	}

	return fx;
}


void EffectRackView::editEffectControls(Effect* effect)
{
	if (effect == nullptr) { return; }

	for (const auto& effectView : m_effectViews)
	{
		if (effectView->effect() == effect)
		{
			effectView->editControls();
			return;
		}
	}
}


Effect* EffectRackView::findEffectByPluginName(const QString& pluginName) const
{
	if (!fxChain()) { return nullptr; }

	for (Effect* e : fxChain()->effects())
	{
		if (e->descriptor() != nullptr && pluginName == QString::fromUtf8(e->descriptor()->name))
		{
			return e;
		}
	}

	return nullptr;
}




} // namespace lmms::gui
