/*
 * eqparameterwidget.cpp - defination of EqParameterWidget class.
 *
 * Copyright (c) 2014 David French <dave/dot/french3/at/googlemail/dot/com>
 * Copyright (c) 2015 Steffen Baranowsky <BaraMGB/at/freenet/dot/de>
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


#include "EqParameterWidget.h"

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QWidget>

#include "AutomatableModel.h"
#include "EqCurve.h"


namespace lmms::gui
{


EqParameterWidget::EqParameterWidget( QWidget *parent, EqControls * controls ) :
	QWidget( parent ),
	m_displayWidth ( 450 ),
	m_displayHeigth ( 200 ),
	m_controls ( controls )

{
	m_bands = new EqBand[8];
	resize( m_displayWidth, m_displayHeigth );
	float totalHeight = 36; // gain range from -18 to +18
	m_pixelsPerUnitHeight = m_displayHeigth / totalHeight;
	m_pixelsPerOctave = EqHandle::freqToXPixel( 10000, m_displayWidth ) - EqHandle::freqToXPixel( 5000, m_displayWidth );

	//GraphicsScene and GraphicsView stuff
	auto scene = new QGraphicsScene(this);
	scene->setSceneRect( 0, 0, m_displayWidth, m_displayHeigth );
	auto view = new QGraphicsView(this);
	view->setStyleSheet( "border-style: none; background: transparent;" );
	view->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	view->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	view->setScene( scene );

	//adds the handles
	m_handleList.reserve(bandCount());
	for ( int i = 0; i < bandCount(); i++ )
	{
		m_handle = new EqHandle ( i, m_displayWidth, m_displayHeigth );
		m_handleList.append(m_handle);
		m_handle->setZValue( 1 );
		scene->addItem( m_handle );
	}

	//adds the curve widget
	m_eqcurve = new EqCurve(&m_handleList, m_displayWidth, m_displayHeigth);
	scene->addItem( m_eqcurve );
	for ( int i = 0; i < bandCount(); i++ )
	{
		// if the data of handle position has changed update the models
		QObject::connect(m_handleList.at(i), SIGNAL(positionChanged()), this, SLOT(updateModels()));
	}
}




EqParameterWidget::~EqParameterWidget()
{
	if( m_bands )
	{
		delete[] m_bands;
		m_bands = 0;
	}
}




EqBand *EqParameterWidget::getBandModels( int i )
{
	return &m_bands[i];
}




void EqParameterWidget::updateHandle()
{
	m_eqcurve->setModelChanged( true );

	const QObject* source = sender();
	bool anyHover = false;
	for ( int j = 0; j < bandCount(); j++ )
	{
		if ( m_handleList.at(j)->isMouseHover() ) { anyHover = true; break; }
	}

	bool changed = false;
	for( int i = 0 ; i < bandCount(); i++ )
	{
		// Only touch the band whose model actually changed. Updating all eight
		// handles (and their QGraphicsItems) on every model change caused a
		// large repaint/update cascade while dragging an EQ handle.
		const bool isBandModel = source == m_bands[i].freq
			|| source == m_bands[i].res
			|| (m_bands[i].gain != nullptr && source == m_bands[i].gain)
			|| source == m_bands[i].active;
		if (!isBandModel) { continue; }

		if (!m_handleList.at(i)->mousePressed()) // prevents a short circuit between handle and data model
		{
			//sets the band on active if a fader or a knob is moved
			if ( !anyHover && source != m_bands[i].active )
			{
				if ( source == m_bands[i].gain || source == m_bands[i].freq || source == m_bands[i].res )
				{
					m_bands[i].active->setValue( true );
				}
			}
			changeHandle( i );
		}
		else { m_handleList.at(i)->setHandleActive(m_bands[i].active->value()); }
		changed = true;
	}

	// High-pass / low-pass filter type buttons affect the outer bands.
	const bool hpType = source == m_bands[0].hp12 || source == m_bands[0].hp24 || source == m_bands[0].hp48;
	const bool lpType = source == m_bands[7].lp12 || source == m_bands[7].lp24 || source == m_bands[7].lp48;
	if (hpType || lpType)
	{
		if (m_bands[0].hp12->value()) m_handleList.at(0)->sethp12();
		if (m_bands[0].hp24->value()) m_handleList.at(0)->sethp24();
		if (m_bands[0].hp48->value()) m_handleList.at(0)->sethp48();
		if (m_bands[7].lp12->value()) m_handleList.at(7)->setlp12();
		if (m_bands[7].lp24->value()) m_handleList.at(7)->setlp24();
		if (m_bands[7].lp48->value()) m_handleList.at(7)->setlp48();
		m_handleList.at(0)->update();
		m_handleList.at(7)->update();
		changed = true;
	}

	if (changed)
	{
		m_eqcurve->setModelChanged( true );
		m_eqcurve->update();
	}
}




void EqParameterWidget::changeHandle( int i )
{
	//fill x, y, and bw with data from model
	float x = EqHandle::freqToXPixel( m_bands[i].freq->value(), m_displayWidth );
	float y = m_handleList.at(i)->y();
	//for pass filters there is no gain model
	if( m_bands[i].gain )
	{
		float gain = m_bands[i].gain->value();
		y = EqHandle::gainToYPixel( gain, m_displayHeigth, m_pixelsPerUnitHeight );
	}
	float bw = m_bands[i].res->value();

	// set the handle position, filter type for each handle
	switch ( i )
	{
	case 0 :
		m_handleList.at(i)->setType(EqHandleType::HighPass);
		m_handleList.at(i)->setPos(x, m_displayHeigth / 2);
		break;
	case 1:
		m_handleList.at(i)->setType(EqHandleType::LowShelf);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 2:
		m_handleList.at(i)->setType(EqHandleType::Para);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 3:
		m_handleList.at(i)->setType(EqHandleType::Para);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 4:
		m_handleList.at(i)->setType(EqHandleType::Para);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 5:
		m_handleList.at(i)->setType(EqHandleType::Para);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 6:
		m_handleList.at(i)->setType(EqHandleType::HighShelf);
		m_handleList.at(i)->setPos(x, y);
		break;
	case 7:
		m_handleList.at(i)->setType(EqHandleType::LowPass);
		m_handleList.at(i)->setPos(QPointF(x, m_displayHeigth / 2));
		break;
	}

	// set resonance/bandwidth for each handle
	if (m_handleList.at(i)->getResonance() != bw) { m_handleList.at(i)->setResonance(bw); }

	// and the active status
	m_handleList.at(i)->setHandleActive(m_bands[i].active->value());
	m_handleList.at(i)->update();
	m_eqcurve->update();
}



//this is called if a handle is moved
void EqParameterWidget::updateModels()
{
	// Only write back the band of the handle that actually moved.
	int moved = -1;
	for ( int i = 0; i < bandCount(); ++i )
	{
		if ( sender() == m_handleList.at(i) ) { moved = i; break; }
	}
	if ( moved < 0 ) { return; }

	auto* handle = m_handleList.at(moved);
	auto& band = m_bands[moved];
	band.freq->setValue(EqHandle::xPixelToFreq(handle->x(), m_displayWidth));
	if ( band.gain != nullptr )
	{
		band.gain->setValue(
			EqHandle::yPixelToGain(handle->y(), m_displayHeigth, m_pixelsPerUnitHeight));
	}
	band.res->setValue(handle->getResonance());
	band.active->setValue(true);
	handle->setHandleActive(true);
	m_eqcurve->setModelChanged(true);
	m_eqcurve->update();
}




EqBand::EqBand() :
	gain ( 0 ),
	res ( 0 ),
	freq ( 0 ),
	color ( QColor( 255, 255, 255 ) ),
	x( 0 ),
	y( 0 ),
	name ( QString( "" ) ),
	peakL( 0 ),
	peakR( 0 )
{
}


} // namespace lmms::gui
