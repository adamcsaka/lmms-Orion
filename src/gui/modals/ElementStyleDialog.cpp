/*
 * ElementStyleDialog.cpp - per-element color/texture override editor
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "ElementStyleDialog.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSlider>
#include <QVBoxLayout>

#include "ColorChooser.h"
#include "ConfigManager.h"
#include "embed.h"
#include "ThemeManager.h"

namespace lmms::gui
{

namespace
{

// Procedural tile generator: 0=None 1=Noise 2=Gradient 3=Checker 4=Stripes
QImage makeTile(int type, const QColor& c1, const QColor& c2, int opacityPct)
{
	constexpr int S = 128;
	QImage img( S, S, QImage::Format_ARGB32 );
	img.fill( Qt::transparent );

	auto blend = []( const QColor& a, const QColor& b, float t ) {
		return QColor::fromRgbF(
				qBound( 0.0f, a.redF() + ( b.redF() - a.redF() ) * t, 1.0f ),
				qBound( 0.0f, a.greenF() + ( b.greenF() - a.greenF() ) * t, 1.0f ),
				qBound( 0.0f, a.blueF() + ( b.blueF() - a.blueF() ) * t, 1.0f ) );
	};

	auto rng = QRandomGenerator::global();
	for( int y = 0; y < S; ++y )
	{
		for( int x = 0; x < S; ++x )
		{
			QColor px;
			switch( type )
			{
				case 1: // Noise: random blend of the two colors
					px = blend( c1, c2, rng->bounded( 256 ) / 255.0f );
					break;
				case 2: // Gradient: diagonal c1 -> c2
					px = blend( c1, c2, ( x + y ) / ( 2.0f * S ) );
					break;
				case 3: // Checkerboard 16px cells
					px = ( ( x / 16 ) + ( y / 16 ) ) % 2 ? c1 : c2;
					break;
				case 4: // Vertical stripes 8px
					px = ( x / 8 ) % 2 ? c1 : c2;
					break;
				default:
					px = c1;
					break;
			}
			px.setAlpha( qRound( px.alpha() * opacityPct / 100.0 ) );
			img.setPixelColor( x, y, px );
		}
	}
	return img;
}

QString texturePathFor( const QString& key )
{
	QString dir = ConfigManager::inst()->workingDir() + "themes/textures/";
	QDir().mkpath( dir );
	return dir + "elem_" + key + ".png";
}

} // namespace


ElementStyleDialog::ElementStyleDialog(const QString& elementKey,
		const QString& title, const ElementStyle& current, QWidget* parent) :
	QDialog( parent ),
	m_key( elementKey )
{
	setWindowTitle( tr( "Element Style: %1" ).arg( title ) );
	setWindowIcon( embed::getIconPixmap( "colorize" ) );
	setModal( true );

	m_result = current;
	if( !current.color.isEmpty() ) { m_color = QColor( current.color ); }
	m_texColor1 = QColor( ThemeManager::inst()->currentTheme().accentColor );
	m_texColor2 = QColor( ThemeManager::inst()->currentTheme().windowColor );
	m_result.opacity = current.opacity;

	auto* layout = new QVBoxLayout( this );

	// Element color (with alpha channel)
	auto* colorRow = new QHBoxLayout;
	colorRow->addWidget( new QLabel( tr( "Element color:" ), this ) );
	m_colorBtn = new QPushButton( this );
	m_colorBtn->setMinimumHeight( 26 );
	m_colorBtn->setCursor( Qt::PointingHandCursor );
	connect( m_colorBtn, &QPushButton::clicked, this, &ElementStyleDialog::pickElementColor );
	colorRow->addWidget( m_colorBtn, 1 );
	auto* clearColorBtn = new QPushButton( tr( "None" ), this );
	connect( clearColorBtn, &QPushButton::clicked, this, [this]() {
		m_color = QColor();
		updatePreview();
	} );
	colorRow->addWidget( clearColorBtn );
	layout->addLayout( colorRow );

	// Texture generator
	auto* texGroup = new QGroupBox( tr( "Texture" ), this );
	auto* texLayout = new QGridLayout( texGroup );

	texLayout->addWidget( new QLabel( tr( "Type:" ), texGroup ), 0, 0 );
	m_texTypeCombo = new QComboBox( texGroup );
	m_texTypeCombo->addItem( tr( "None" ) );
	m_texTypeCombo->addItem( tr( "Noise" ) );
	m_texTypeCombo->addItem( tr( "Gradient" ) );
	m_texTypeCombo->addItem( tr( "Checker" ) );
	m_texTypeCombo->addItem( tr( "Stripes" ) );
	// Restore previous texture type if a texture file exists
	if( !current.texture.isEmpty() )
	{
		// We cannot recover the type from the PNG; default to Noise.
		m_texTypeCombo->setCurrentIndex( 1 );
	}
	connect( m_texTypeCombo, &QComboBox::currentIndexChanged,
			this, &ElementStyleDialog::updatePreview );
	texLayout->addWidget( m_texTypeCombo, 0, 1 );

	texLayout->addWidget( new QLabel( tr( "Color 1:" ), texGroup ), 1, 0 );
	m_texColor1Btn = new QPushButton( texGroup );
	m_texColor1Btn->setMinimumHeight( 24 );
	m_texColor1Btn->setCursor( Qt::PointingHandCursor );
	connect( m_texColor1Btn, &QPushButton::clicked,
			this, &ElementStyleDialog::pickTexColor1 );
	texLayout->addWidget( m_texColor1Btn, 1, 1 );

	texLayout->addWidget( new QLabel( tr( "Color 2:" ), texGroup ), 2, 0 );
	m_texColor2Btn = new QPushButton( texGroup );
	m_texColor2Btn->setMinimumHeight( 24 );
	m_texColor2Btn->setCursor( Qt::PointingHandCursor );
	connect( m_texColor2Btn, &QPushButton::clicked,
			this, &ElementStyleDialog::pickTexColor2 );
	texLayout->addWidget( m_texColor2Btn, 2, 1 );

	texLayout->addWidget( new QLabel( tr( "Opacity:" ), texGroup ), 3, 0 );
	auto* opRow = new QHBoxLayout;
	m_opacitySlider = new QSlider( Qt::Horizontal, texGroup );
	m_opacitySlider->setRange( 0, 100 );
	m_opacitySlider->setValue( current.opacity * 100 / 255 );
	connect( m_opacitySlider, &QSlider::valueChanged,
			this, &ElementStyleDialog::updatePreview );
	opRow->addWidget( m_opacitySlider, 1 );
	m_opacityLabel = new QLabel( texGroup );
	opRow->addWidget( m_opacityLabel );
	texLayout->addLayout( opRow, 3, 1 );

	layout->addWidget( texGroup );

	m_preview = new QLabel( this );
	m_preview->setFixedSize( 136, 136 );
	m_preview->setFrameShape( QFrame::StyledPanel );
	m_preview->setAlignment( Qt::AlignCenter );
	layout->addWidget( m_preview, 0, Qt::AlignHCenter );

	auto* btnRow = new QHBoxLayout;
	btnRow->addStretch();
	auto* okBtn = new QPushButton( tr( "OK" ), this );
	okBtn->setDefault( true );
	connect( okBtn, &QPushButton::clicked, this, [this]() {
		// Bake the result: regenerate texture if needed
		m_result.color = m_color.isValid() ? m_color.name( QColor::HexArgb ) : QString();
		if( m_color.isValid() && m_color.alpha() == 255 )
		{
			m_result.color = m_color.name();
		}
		m_result.opacity = qRound( m_opacitySlider->value() * 255.0 / 100.0 );
		if( m_texTypeCombo->currentIndex() > 0 )
		{
			const QString path = texturePathFor( m_key );
			if( generateTexture().save( path, "PNG" ) )
			{
				m_result.texture = path;
			}
		}
		else
		{
			m_result.texture.clear();
		}
		accept();
	} );
	btnRow->addWidget( okBtn );
	auto* cancelBtn = new QPushButton( tr( "Cancel" ), this );
	connect( cancelBtn, &QPushButton::clicked, this, &QDialog::reject );
	btnRow->addWidget( cancelBtn );
	layout->addLayout( btnRow );

	updatePreview();
}


void ElementStyleDialog::pickElementColor()
{
	ColorChooser dlg( m_color.isValid() ? m_color : QColor( "#888888" ), this );
	dlg.setOption( QColorDialog::ShowAlphaChannel, true );
	if( dlg.exec() == QDialog::Accepted )
	{
		m_color = dlg.selectedColor();
		updatePreview();
	}
}


void ElementStyleDialog::pickTexColor1()
{
	ColorChooser dlg( m_texColor1, this );
	if( dlg.exec() == QDialog::Accepted )
	{
		m_texColor1 = dlg.selectedColor();
		updatePreview();
	}
}


void ElementStyleDialog::pickTexColor2()
{
	ColorChooser dlg( m_texColor2, this );
	if( dlg.exec() == QDialog::Accepted )
	{
		m_texColor2 = dlg.selectedColor();
		updatePreview();
	}
}


QImage ElementStyleDialog::generateTexture() const
{
	return makeTile( m_texTypeCombo->currentIndex(),
			m_texColor1, m_texColor2, m_opacitySlider->value() );
}


void ElementStyleDialog::updatePreview()
{
	// Element color swatch
	if( m_color.isValid() )
	{
		m_colorBtn->setText( m_color.name( QColor::HexArgb ).toUpper() );
		m_colorBtn->setStyleSheet( QStringLiteral(
			"QPushButton { background-color: %1; color: %2; font-weight: bold;"
			" border-radius: 4px; border: 1px solid #555; }")
			.arg( m_color.name() )
			.arg( m_color.lightness() > 160 ? "#111111" : "#ffffff" ) );
	}
	else
	{
		m_colorBtn->setText( tr( "Theme default" ) );
		m_colorBtn->setStyleSheet( QString() );
	}

	// Texture color swatches
	auto formatSwatch = []( QPushButton* btn, const QColor& c ) {
		btn->setStyleSheet( QStringLiteral(
			"QPushButton { background-color: %1; border-radius: 4px;"
			" border: 1px solid #555; }").arg( c.name() ) );
	};
	formatSwatch( m_texColor1Btn, m_texColor1 );
	formatSwatch( m_texColor2Btn, m_texColor2 );

	const int op = m_opacitySlider->value();
	m_opacityLabel->setText( QStringLiteral( "%1%" ).arg( op ) );

	// Preview: checkerboard under a generated tile (or flat color if no tile)
	QImage preview( 128, 128, QImage::Format_ARGB32 );
	{
		QPainter p( &preview );
		for( int y = 0; y < 128; y += 16 )
		{
			for( int x = 0; x < 128; x += 16 )
			{
				p.fillRect( x, y, 16, 16,
						( ( x + y ) / 16 ) % 2 ? QColor( "#666666" ) : QColor( "#333333" ) );
			}
		}
		if( m_texTypeCombo->currentIndex() > 0 )
		{
			p.drawImage( 0, 0, generateTexture() );
		}
	}
	m_preview->setPixmap( QPixmap::fromImage( preview ).scaled( 128, 128 ) );
}


} // namespace lmms::gui
