/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPoint>
#include <QSize>
#include <QString>
#include <cstdint>
#include <mutex>

namespace ww {

enum class Channel { Lyrics = 0, Scripture = 1 };

// What is on screen (or previewed) for one channel.
struct CardContent {
	QString label;  // reference bar: "ROMANS 8:28" or "AMAZING GRACE · VERSE 1"
	QString text;   // main text
	QString badge;  // translation badge: "KJV"
	QString text2;  // second translation (compare)
	QString badge2; // "WEB"
	bool isEmpty() const { return text.isEmpty() && text2.isEmpty(); }
	bool operator==(const CardContent &o) const
	{
		return label == o.label && text == o.text && badge == o.badge && text2 == o.text2 && badge2 == o.badge2;
	}
};

struct CardStyle {
	enum Background { Light = 0, Dark, CustomColor, Transparent, Image };
	enum Scaling { Cover = 0, Contain, Stretch };
	enum Align { Left = 0, Center, Right };
	enum Position { BottomCenter = 0, BottomLeft, BottomRight, Middle, TopCenter, FullScreen };
	enum TwoLayout { SideBySide = 0, Stacked };

	int background = Light;
	QColor customColor = QColor(24, 48, 96);
	int opacity = 100; // card opacity, percent
	QString imagePath;
	int scaling = Cover;
	bool shadow = true;
	int shadowIntensity = 40; // 0..100
	QFont font = QFont("Arial");
	int fontSize = 44; // px at 1080p
	bool autoTextColor = true;
	QColor textColor = Qt::white;
	int align = Center;
	bool liveDot = true;
	bool referenceBar = true;
	int position = BottomCenter;
	int widthPercent = 62;
	int margin = 64; // px at 1080p
	int radius = 14; // px at 1080p
	int twoLayout = SideBySide;
	bool badges = true;
	int maxHeightPercent = 45;
};

struct RenderedCard {
	QImage image; // premultiplied ARGB32, card plus shadow padding
	QPoint pos;   // top-left on the canvas
	bool isNull() const { return image.isNull(); }
};

// Draws the card for a canvas size. Thread-safe (no shared state).
RenderedCard renderCard(const CardStyle &style, const CardContent &content, QSize canvas, bool live = true);

// What the Lower Third sources show. The dock writes, sources read.
class LiveState {
public:
	static LiveState &instance();
	void set(Channel ch, const CardContent &c);
	CardContent get(Channel ch, uint64_t *version = nullptr) const;

private:
	mutable std::mutex mutex_;
	CardContent content_[2];
	uint64_t version_[2] = {1, 1};
};

} // namespace ww
