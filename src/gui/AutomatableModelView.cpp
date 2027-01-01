/*
 * AutomatableModelView.cpp - implementation of AutomatableModelView
 *
 * Copyright (c) 2011-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QVBoxLayout>

#include "AutomatableModelView.h"
#include "AutomationClip.h"
#include "ControlShortcuts.h"
#include "ControllerConnectionDialog.h"
#include "ControllerConnection.h"
#include "embed.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "KeyboardShortcuts.h"
#include "MainWindow.h"
#include "PatternStore.h"
#include "PianoRoll.h"
#include "Song.h"
#include "StringPairDrag.h"
#include "Track.h"
#include "TrackContainer.h"
#include "VelocityMappingDialog.h"
#include "Clipboard.h"

#include "AutomationEditor.h"


namespace lmms::gui
{

static float floatFromClipboard(bool* ok=nullptr);

AutomatableModelView::AutomatableModelView( Model* model, QWidget* _this ) :
	ModelView( model, _this ),
	m_conversionFactor( 1.0 )
{
	widget()->setAcceptDrops( true );
	widget()->setCursor(Qt::PointingHandCursor);
	// make every model-view control (knob/fader/slider/spinbox/button)
	// eligible for per-control keyboard shortcuts
	controlShortcuts()->registerTarget( widget() );
}

void AutomatableModelView::addDefaultActions( QMenu* menu )
{
	AutomatableModel* model = modelUntyped();

	auto amvSlots = new AutomatableModelViewSlots(this, menu);

	menu->addAction( embed::getIconPixmap( "reload" ),
						AutomatableModel::tr( "&Reset (%1%2)" ).
							arg( model->initValue<float>() * m_conversionFactor ).
							arg( m_unit ),
						model, SLOT(reset()));

	menu->addSeparator();
	menu->addAction( embed::getIconPixmap( "edit_copy" ),
						AutomatableModel::tr( "&Copy value (%1%2)" ).
							arg( model->value<float>() * m_conversionFactor ).
							arg( m_unit ),
						amvSlots, SLOT(copyToClipboard()));

	bool canPaste = true;
	const float valueToPaste = floatFromClipboard(&canPaste);
	const QString pasteDesc = canPaste ?
					AutomatableModel::tr( "&Paste value (%1%2)").
						arg( valueToPaste ).
						arg( m_unit )
					: AutomatableModel::tr( "&Paste value");
	QAction* pasteAction = menu->addAction( embed::getIconPixmap( "edit_paste" ),
						pasteDesc, amvSlots, SLOT(pasteFromClipboard()));
	pasteAction->setEnabled(canPaste);

	menu->addSeparator();

	if (model->isLinked())
	{
		menu->addAction(embed::getIconPixmap("edit_unlink"),
							AutomatableModel::tr("Remove all linked controls"),
							model, SLOT(unlink()));
		menu->addSeparator();
	}

	QString controllerTxt;
	if( model->controllerConnection() )
	{
		Controller* cont = model->controllerConnection()->getController();
		if( cont )
		{
			controllerTxt = AutomatableModel::tr( "Connected to %1" ).arg( cont->name() );
		}
		else
		{
			controllerTxt = AutomatableModel::tr( "Connected to controller" );
		}

		QMenu* contMenu = menu->addMenu( embed::getIconPixmap( "controller" ), controllerTxt );

		contMenu->addAction( embed::getIconPixmap( "controller" ),
								AutomatableModel::tr("Edit connection..."),
								amvSlots, SLOT(execConnectionDialog()));
		contMenu->addAction( embed::getIconPixmap( "cancel" ),
								AutomatableModel::tr("Remove connection"),
								amvSlots, SLOT(removeConnection()));
	}
	else
	{
		menu->addAction( embed::getIconPixmap( "controller" ),
							AutomatableModel::tr("Connect to controller..."),
							amvSlots, SLOT(execConnectionDialog()));
	}

	menu->addSeparator();
	menu->addAction( embed::getIconPixmap( "controller" ),
						AutomatableModel::tr( "Connect to VMAP…" ),
						amvSlots, SLOT(execVmapDialog()));
}




void AutomatableModelView::setModel( Model* model, bool isOldModelValid )
{
	ModelView::setModel( model, isOldModelValid );
}




// Unsets the current model by setting a dummy empty model. The dummy model is marked as
// "defaultConstructed", so the next call to setModel will delete it.
void AutomatableModelView::unsetModel()
{
	if (dynamic_cast<FloatModelView*>(this))
	{
		setModel(new FloatModel(0, 0, 0, 1, nullptr, QString(), true));
	}
	else if (dynamic_cast<IntModelView*>(this))
	{
		setModel(new IntModel(0, 0, 0, nullptr, QString(), true));
	}
	else if (dynamic_cast<BoolModelView*>(this))
	{
		setModel(new BoolModel(false, nullptr, QString(), true));
	}
	else
	{
		ModelView::unsetModel();
	}
}




void AutomatableModelView::mousePressEvent( QMouseEvent* event )
{
	if (event->button() == Qt::LeftButton && event->modifiers() & KBD_COPY_MODIFIER)
	{
		new gui::StringPairDrag( "automatable_model", QString::number( modelUntyped()->id() ), QPixmap(), widget() );
		event->accept();
	}
	else if( event->button() == Qt::MiddleButton )
	{
		modelUntyped()->reset();
	}
}


void AutomatableModelView::setConversionFactor( float factor )
{
	if( factor != 0.0 )
	{
		m_conversionFactor = factor;
	}
}


float AutomatableModelView::getConversionFactor()
{
	return m_conversionFactor;
}


AutomatableModelViewSlots::AutomatableModelViewSlots( AutomatableModelView* amv, QObject* parent ) :
	QObject(),
	m_amv( amv )
{
	connect( parent, SIGNAL(destroyed()), this, SLOT(deleteLater()), Qt::QueuedConnection );
}




void AutomatableModelViewSlots::execConnectionDialog()
{
	// TODO[pg]: Display a dialog with list of controllers currently in the song
	// in addition to any system MIDI controllers
	AutomatableModel* m = m_amv->modelUntyped();

	m->displayName();
	gui::ControllerConnectionDialog d( getGUI()->mainWindow(), m );

	if( d.exec() == 1 )
	{
		// Actually chose something
		if( d.chosenController() )
		{
			// Update
			if( m->controllerConnection() )
			{
				m->controllerConnection()->setController( d.chosenController() );
				m->controllerConnection()->setModulation( d.modAmount(),
						d.modPhase(), d.modSpeed(), d.modInvert(), d.modBase() );
				m->controllerConnection()->setModulationEnabled( d.modEnabled() );
			}
			// New
			else
			{
				auto cc = new ControllerConnection(d.chosenController());
				cc->setModulation( d.modAmount(),
						d.modPhase(), d.modSpeed(), d.modInvert(), d.modBase() );
				cc->setModulationEnabled( d.modEnabled() );
				m->setControllerConnection( cc );
				//cc->setTargetName( m->displayName() );
			}
		}
		// no controller, so delete existing connection
		else
		{
			removeConnection();
		}
	}
}




void AutomatableModelViewSlots::execVmapDialog()
{
	AutomatableModel* model = m_amv->modelUntyped();
	if( model == nullptr )
	{
		return;
	}

	// Collect every instrument track in the song and the pattern store so
	// the user can pick which track's VMAP should drive this control.
	QList<InstrumentTrack*> tracks;
	auto collect = [&tracks]( TrackContainer* container )
	{
		if( container == nullptr ) { return; }
		for( Track* t : container->tracks() )
		{
			if( auto* it = dynamic_cast<InstrumentTrack*>( t ) )
			{
				tracks.append( it );
			}
		}
	};
	collect( Engine::getSong() );
	collect( Engine::patternStore() );

	if( tracks.isEmpty() )
	{
		QMessageBox::information( getGUI()->mainWindow(),
			AutomatableModel::tr( "Connect to VMAP" ),
			AutomatableModel::tr( "The project has no instrument tracks to bind a mapping to." ) );
		return;
	}

	QDialog pickDialog( getGUI()->mainWindow() );
	pickDialog.setWindowTitle( AutomatableModel::tr( "Connect to VMAP" ) );
	auto* pickLayout = new QVBoxLayout( &pickDialog );
	pickLayout->addWidget( new QLabel( AutomatableModel::tr(
		"Bind \"%1\" to a trigger source of which instrument track?" )
		.arg( model->displayName() ), &pickDialog ) );
	auto* trackCombo = new QComboBox( &pickDialog );
	for( auto* t : tracks )
	{
		trackCombo->addItem( t->name() );
	}
	pickLayout->addWidget( trackCombo );
	auto* pickButtons = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &pickDialog );
	connect( pickButtons, &QDialogButtonBox::accepted, &pickDialog, &QDialog::accept );
	connect( pickButtons, &QDialogButtonBox::rejected, &pickDialog, &QDialog::reject );
	pickLayout->addWidget( pickButtons );

	if( pickDialog.exec() != QDialog::Accepted )
	{
		return;
	}

	auto* track = tracks.at( trackCombo->currentIndex() );
	VelocityMappingDialog vmapDialog( track, getGUI()->mainWindow(), model );
	vmapDialog.exec();

	// Refresh the VMAP lanes in the piano roll's note-edit selector.
	if( auto* pr = getGUI()->pianoRoll() )
	{
		pr->refreshVmapLanes();
	}
}




void AutomatableModelViewSlots::removeConnection()
{
	AutomatableModel* m = m_amv->modelUntyped();

	if( m->controllerConnection() )
	{
		delete m->controllerConnection();
		m->setControllerConnection( nullptr );
	}
}




void AutomatableModelViewSlots::copyToClipboard()
{
	// For copyString() and MimeType enum class
	using namespace Clipboard;

	copyString( QString::number( m_amv->value<float>() * m_amv->getConversionFactor() ), MimeType::Default );
}

void AutomatableModelViewSlots::pasteFromClipboard()
{
	bool isNumber = false;
	const float number = floatFromClipboard(&isNumber);
	if (isNumber) {
		m_amv->modelUntyped()->setValue(number / m_amv->getConversionFactor());
	}
}

/// Attempt to parse a float from the clipboard
static float floatFromClipboard(bool* ok)
{
	// For getString() and MimeType enum class
	using namespace Clipboard;

	return getString( MimeType::Default ).toFloat(ok);
}


} // namespace lmms::gui
