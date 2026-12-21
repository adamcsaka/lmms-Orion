#include "BarModelEditor.h"

#include <QPainter>

namespace lmms::gui
{

BarModelEditor::BarModelEditor(QString text, FloatModel * floatModel, QWidget * parent) :
	FloatModelEditorBase(DirectionOfManipulation::Horizontal, parent),
	m_text(text),
	m_backgroundBrush(palette().base()),
	m_barBrush(palette().button()),
	m_textColor(palette().text().color())
{
	setModel(floatModel);
	connect(this, &BarModelEditor::sliderPressed, this, [this] { setPosition(m_lastMousePos); });
}

QSizePolicy BarModelEditor::sizePolicy() const
{
	return QSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

QSize BarModelEditor::minimumSizeHint() const
{
	auto const fm = fontMetrics();
	return QSize(50, fm.height() + 6);
}

QSize BarModelEditor::sizeHint() const
{
	return minimumSizeHint();
}

QBrush const & BarModelEditor::getBackgroundBrush() const
{
	return m_backgroundBrush;
}

void BarModelEditor::setBackgroundBrush(QBrush const & backgroundBrush)
{
	m_backgroundBrush = backgroundBrush;
}

QBrush const & BarModelEditor::getBarBrush() const
{
	return m_barBrush;
}

void BarModelEditor::setBarBrush(QBrush const & barBrush)
{
	m_barBrush = barBrush;
}

QColor const & BarModelEditor::getTextColor() const
{
	return m_textColor;
}

void BarModelEditor::setTextColor(QColor const & textColor)
{
	m_textColor = textColor;
}


void BarModelEditor::setPosition(const QPoint& p)
{
	FloatModel* mod = model();
	if (mod->range() == 0) { return; }

	const QRect valueArea = valueRect();
	if (valueArea.width() <= 0) { return; }

	// During a drag the real cursor is pinned by the hidden drag cursor and
	// the base class passes the accumulated virtual position here. Remember
	// it (clamped to the bar) so the next relative movement continues from
	// the current value instead of snapping back to the press position.
	const int clampedX = qBound(valueArea.left(), p.x(), valueArea.right());
	m_lastMousePos = QPoint(clampedX, p.y());

	const float percentage = static_cast<float>(clampedX - valueArea.left()) / valueArea.width();
	const float scaledValue = mod->inverseNormValue(percentage);
	const auto step = mod->step<float>();
	const float roundedValue = std::round(scaledValue / step) * step;
	mod->setValue(roundedValue); // percentage could have been outside 0..1, but it gets clamped in here
}


QRect BarModelEditor::valueRect() const
{
	return rect().marginsRemoved(m_valueRectMargins);
}


void BarModelEditor::paintEvent(QPaintEvent *event)
{
	QWidget::paintEvent(event);

	QRect const r = rect();

	QPainter painter(this);

	// Paint the base rectangle into which the bar and the text go
	QBrush const & backgroundBrush = getBackgroundBrush();
	painter.setPen(backgroundBrush.color());
	painter.setBrush(backgroundBrush);
	painter.drawRect(r);

	// Paint the bar
	auto const* mod = model();
	auto const percentage = mod->normValue(mod->value());

	QBrush const & barBrush = getBarBrush();
	painter.setPen(barBrush.color());
	painter.setBrush(barBrush);
	QPoint const startPoint = valueRect().topLeft();
	QPoint endPoint = valueRect().bottomRight();
	endPoint.setX(startPoint.x() + percentage * (endPoint.x() - startPoint.x()));

	painter.drawRect(QRect(startPoint, endPoint));


	// Draw the text into the value rectangle but move it slightly to the right
	QRect const textRect = valueRect().marginsRemoved(QMargins(3, 0, 0, 0));

	// Elide the text if needed
	auto const fm = fontMetrics();
	QString const elidedText = fm.elidedText(m_text, Qt::ElideRight, textRect.width());

	// Now draw the text
	painter.setPen(getTextColor());
	painter.drawText(textRect, elidedText);
}

} // namespace lmms::gui
