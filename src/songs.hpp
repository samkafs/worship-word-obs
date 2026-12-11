/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace ww {

struct Section {
	QString name; // "Verse 1", "Chorus"
	QStringList lines;
	QString shortName() const; // "V1", "C", "B"
};

struct Slide {
	int section = 0; // index into Song::sections
	QString text;
};

struct Song {
	QString path;
	QString title;
	QString author;
	QVector<Section> sections;

	// linesPerSlide 0 = one slide per section (stanza)
	QVector<Slide> slides(int linesPerSlide) const;
	bool matches(const QString &query) const; // title, author or lyrics
	QString toText() const;                   // back to the .txt format
};

// Song text format:
//   Title: Amazing Grace
//   Author: John Newton
//
//   [Verse 1]
//   line
//   line
//
// A blank line or a [Label] starts a new section. Unlabelled sections are
// named "Verse 1", "Verse 2"...
Song parseSong(const QString &text, const QString &fallbackTitle = QString());

// Load all .txt songs in a folder, sorted by title.
QVector<Song> loadSongLibrary(const QString &dir);

// A file name that is safe on every OS for a song title.
QString songFileName(const QString &title);

} // namespace ww
