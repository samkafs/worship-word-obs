/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "card.hpp"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QTextOption>
#include <algorithm>
#include <cmath>

namespace ww {

LiveState &LiveState::instance()
{
	static LiveState s;
	return s;
}

void LiveState::set(Channel ch, const CardContent &c)
{
	std::lock_guard<std::mutex> lock(mutex_);
	const int i = static_cast<int>(ch);
	if (content_[i] == c)
		return;
	content_[i] = c;
	version_[i]++;
}

CardContent LiveState::get(Channel ch, uint64_t *version) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	const int i = static_cast<int>(ch);
	if (version)
		*version = version_[i];
	return content_[i];
}

// ---------------------------------------------------------------------------

namespace {

struct Colors {
	QColor bg;
	QColor text;
	QColor label;
	bool fill = true;
};

Colors colorsFor(const CardStyle &s)
{
	Colors c;
	switch (s.background) {
	case CardStyle::Light:
		c.bg = Qt::white;
		c.text = QColor(17, 17, 20);
		c.label = QColor(110, 110, 118);
		break;
	case CardStyle::Dark:
		c.bg = QColor(14, 14, 17);
		c.text = Qt::white;
		c.label = QColor(170, 170, 178);
		break;
	case CardStyle::CustomColor: {
		c.bg = s.customColor;
		const double lum = 0.2126 * c.bg.redF() + 0.7152 * c.bg.greenF() + 0.0722 * c.bg.blueF();
		c.text = lum > 0.6 ? QColor(17, 17, 20) : Qt::white;
		c.label = lum > 0.6 ? QColor(70, 70, 78) : QColor(220, 220, 226);
		break;
	}
	case CardStyle::Transparent:
		c.fill = false;
		c.text = Qt::white;
		c.label = QColor(230, 230, 235);
		break;
	case CardStyle::Image:
	default:
		c.bg = QColor(0, 0, 0);
		c.text = Qt::white;
		c.label = QColor(225, 225, 230);
		break;
	}
	if (!s.autoTextColor) {
		c.text = s.textColor;
		QColor l = s.textColor;
		l.setAlphaF(0.75f);
		c.label = l;
	}
	return c;
}

int alignFlags(int align)
{
	switch (align) {
	case CardStyle::Left:
		return Qt::AlignLeft;
	case CardStyle::Right:
		return Qt::AlignRight;
	default:
		return Qt::AlignHCenter;
	}
}

int textHeight(const QFont &f, int width, const QString &text, int flags)
{
	if (text.isEmpty())
		return 0;
	QFontMetrics fm(f);
	return fm.boundingRect(QRect(0, 0, std::max(1, width), 100000), flags | Qt::TextWordWrap, text).height();
}

} // namespace

RenderedCard renderCard(const CardStyle &s, const CardContent &content, QSize canvas, bool live)
{
	RenderedCard out;
	if (content.isEmpty() || canvas.width() <= 0 || canvas.height() <= 0)
		return out;

	const double k = canvas.height() / 1080.0;
	const bool full = s.position == CardStyle::FullScreen;
	const bool two = !content.text2.isEmpty();
	const bool side = two && s.twoLayout == CardStyle::SideBySide;
	const Colors col = colorsFor(s);
	const int hflags = alignFlags(s.align);

	const int margin = int(s.margin * k);
	const int pad = int(26 * k);
	const int gap = int(28 * k);
	// Two translations side by side get a wider card so each column stays readable.
	const double widthPct = side ? std::min(90.0, s.widthPercent * 1.6) : double(s.widthPercent);
	const int cardW =
		full ? canvas.width()
		     : std::clamp(int(canvas.width() * widthPct / 100.0), int(200 * k), canvas.width() - 2 * margin);
	const int innerW = cardW - 2 * pad - (full ? 2 * margin : 0);
	const int colW = side ? (innerW - gap) / 2 : innerW;
	const int maxH = full ? canvas.height() - 2 * margin : int(canvas.height() * s.maxHeightPercent / 100.0);

	// Label (reference bar)
	const bool showLabel = s.referenceBar && (!content.label.isEmpty() || (s.liveDot && live));
	QFont lf = s.font;
	lf.setBold(true);
	lf.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
	const int labelPx = std::max(10, int(std::max(15.0, s.fontSize * 0.4) * k));
	lf.setPixelSize(labelPx);
	const int labelH = showLabel ? QFontMetrics(lf).height() + int(10 * k) : 0;

	// Badge font
	QFont bf = lf;
	bf.setPixelSize(std::max(9, int(labelPx * 0.9)));
	const bool showBadges = two && s.badges;
	const int badgeH = showBadges ? QFontMetrics(bf).height() + int(12 * k) : 0;

	// Fit the main text: shrink until it fits the max height
	QFont tf = s.font;
	int px = std::max(8, int(s.fontSize * k));
	int textH = 0;
	for (;;) {
		tf.setPixelSize(px);
		const int h1 = textHeight(tf, colW, content.text, hflags);
		const int h2 = textHeight(tf, colW, content.text2, hflags);
		textH = side ? std::max(h1, h2) + badgeH : h1 + (two ? h2 + gap + 2 * badgeH : 0);
		const int total = 2 * pad + labelH + textH;
		if (total <= maxH || px <= int(12 * k) || px <= 8)
			break;
		px = int(px * 0.92);
	}
	const int cardH = full ? canvas.height() : 2 * pad + labelH + textH;

	// Card placement on the canvas
	int x = (canvas.width() - cardW) / 2, y = canvas.height() - margin - cardH;
	switch (s.position) {
	case CardStyle::BottomLeft:
		x = margin;
		break;
	case CardStyle::BottomRight:
		x = canvas.width() - margin - cardW;
		break;
	case CardStyle::Middle:
		y = (canvas.height() - cardH) / 2;
		break;
	case CardStyle::TopCenter:
		y = margin;
		break;
	case CardStyle::FullScreen:
		x = 0;
		y = 0;
		break;
	default:
		break;
	}

	const int sp = (s.shadow && !full) ? int(30 * k) : 0;
	QImage img(cardW + 2 * sp, cardH + 2 * sp, QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);

	const QRectF card(sp, sp, cardW, cardH);
	const double radius = full ? 0 : s.radius * k;
	QPainterPath shape;
	shape.addRoundedRect(card, radius, radius);
	const double opacity = std::clamp(s.opacity, 0, 100) / 100.0;

	// Soft drop shadow (stacked translucent shapes)
	if (sp > 0 && (col.fill || s.background == CardStyle::Image)) {
		const int steps = 10;
		const double strength = std::clamp(s.shadowIntensity, 0, 100) / 100.0;
		for (int i = steps; i >= 1; i--) {
			const double grow = sp * 0.8 * i / steps;
			QPainterPath sh;
			sh.addRoundedRect(card.adjusted(-grow, -grow + sp * 0.25, grow, grow + sp * 0.25),
					  radius + grow, radius + grow);
			p.fillPath(sh, QColor(0, 0, 0, int(255 * strength * 0.11 * opacity)));
		}
	}

	// Background
	p.save();
	p.setOpacity(opacity);
	if (s.background == CardStyle::Image) {
		QImage bg(s.imagePath);
		if (!bg.isNull()) {
			p.setClipPath(shape);
			QSizeF target = card.size();
			QSizeF src = bg.size();
			QRectF dst = card;
			if (s.scaling != CardStyle::Stretch) {
				QSizeF scaled = src.scaled(target, s.scaling == CardStyle::Cover
									   ? Qt::KeepAspectRatioByExpanding
									   : Qt::KeepAspectRatio);
				dst = QRectF(card.center().x() - scaled.width() / 2,
					     card.center().y() - scaled.height() / 2, scaled.width(), scaled.height());
				if (s.scaling == CardStyle::Contain)
					p.fillPath(shape, Qt::black);
			}
			p.drawImage(dst, bg);
			p.fillPath(shape, QColor(0, 0, 0, 90)); // keep text readable
		} else {
			p.fillPath(shape, QColor(14, 14, 17));
		}
	} else if (col.fill) {
		p.fillPath(shape, col.bg);
	}
	p.restore();

	const int left = sp + pad + (full ? margin : 0);
	int top = sp + pad;
	if (full)
		top = sp + (cardH - labelH - textH) / 2;

	auto drawText = [&](const QRect &r, const QString &t, const QFont &f, const QColor &c, int flags) {
		p.setFont(f);
		if (!col.fill && s.shadow) {
			// floating text needs a shadow to stay readable on video
			const double strength = std::max(0.35, s.shadowIntensity / 100.0);
			p.setPen(QColor(0, 0, 0, int(220 * strength)));
			p.drawText(r.translated(int(2 * k), int(3 * k)), flags, t);
		}
		p.setPen(c);
		p.drawText(r, flags, t);
	};

	// Reference bar: [● LIVE dot] LABEL
	if (showLabel) {
		int lx = left;
		QFontMetrics lfm(lf);
		const QString label = content.label.toUpper();
		int labelW = lfm.horizontalAdvance(label);
		const int dot = (s.liveDot && live) ? int(10 * k) : 0;
		const int dotGap = dot ? int(10 * k) : 0;
		const int totalW = dot + dotGap + labelW;
		if (s.align == CardStyle::Center)
			lx = left + (innerW - totalW) / 2;
		else if (s.align == CardStyle::Right)
			lx = left + innerW - totalW;
		if (dot) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(230, 40, 40));
			p.drawEllipse(QRectF(lx, top + (lfm.height() - dot) / 2.0, dot, dot));
		}
		drawText(QRect(lx + dot + dotGap, top, labelW + 4, lfm.height()), label, lf, col.label,
			 Qt::AlignLeft | Qt::AlignVCenter);
		top += labelH;
	}

	auto drawBadge = [&](int bx, int by, int width, const QString &b) {
		if (!showBadges || b.isEmpty())
			return;
		QFontMetrics bfm(bf);
		const int w = bfm.horizontalAdvance(b) + int(16 * k);
		const int h = bfm.height() + int(4 * k);
		int x0 = bx;
		if (s.align == CardStyle::Center)
			x0 = bx + (width - w) / 2;
		else if (s.align == CardStyle::Right)
			x0 = bx + width - w;
		QPainterPath pill;
		pill.addRoundedRect(QRectF(x0, by, w, h), h / 2.0, h / 2.0);
		QColor pc = col.text;
		pc.setAlphaF(0.12f);
		p.fillPath(pill, pc);
		p.setFont(bf);
		p.setPen(col.text);
		p.drawText(QRect(x0, by, w, h), Qt::AlignCenter, b);
	};

	const int flags = hflags | Qt::AlignTop | Qt::TextWordWrap;
	if (!two) {
		drawText(QRect(left, top, innerW, textH + int(4 * k)), content.text, tf, col.text, flags);
	} else if (side) {
		drawBadge(left, top, colW, content.badge);
		drawBadge(left + colW + gap, top, colW, content.badge2);
		const int ty = top + badgeH;
		drawText(QRect(left, ty, colW, textH), content.text, tf, col.text, flags);
		drawText(QRect(left + colW + gap, ty, colW, textH), content.text2, tf, col.text, flags);
		// divider
		QColor dc = col.text;
		dc.setAlphaF(0.18f);
		p.fillRect(QRectF(left + colW + gap / 2.0 - k, ty, 2 * k, textH - badgeH), dc);
	} else {
		drawBadge(left, top, innerW, content.badge);
		int ty = top + badgeH;
		const int h1 = textHeight(tf, innerW, content.text, hflags);
		drawText(QRect(left, ty, innerW, h1 + int(4 * k)), content.text, tf, col.text, flags);
		ty += h1 + gap;
		drawBadge(left, ty, innerW, content.badge2);
		ty += badgeH;
		drawText(QRect(left, ty, innerW, textH), content.text2, tf, col.text, flags);
	}
	p.end();

	out.image = img;
	out.pos = QPoint(x - sp, y - sp);
	return out;
}

} // namespace ww
