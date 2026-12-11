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
#include <memory>

namespace ww {

struct Book {
	int number = 0; // 1..66 for the Protestant canon, 0 if unknown
	QString name;
	QVector<QStringList> chapters; // chapters[c-1][v-1]
};

struct Ref {
	int book = 0; // canonical book number
	int chapter = 0;
	int verseFrom = 0; // 0 = whole chapter
	int verseTo = 0;
	bool valid() const { return book > 0 && chapter > 0; }
};

struct Hit {
	int book;
	int chapter;
	int verse;
};

// English names of the 66 books, index = book number - 1.
const QStringList &canonicalBookNames();

// Parse references such as "John 3:16", "rom 8 28", "1 Cor 13:4-7",
// "Psalm 23", "II Kings 2:11". Book names and abbreviations are English,
// plus any extra names passed in (e.g. the book names of a translation).
Ref parseReference(const QString &text, const QVector<Book> *extraNames = nullptr);

// Find a canonical book number from a name or abbreviation. 0 if none or ambiguous.
int findBookNumber(const QString &name, const QVector<Book> *extraNames = nullptr);

class Bible {
public:
	QString id;   // short code, from the file name ("KJV")
	QString name; // display name ("King James Version (KJV)")
	QVector<Book> books;

	// Loads .tsv, .json (several common layouts) or .xml (Zefania,
	// OpenSong, Beblia style). Returns nullptr and sets *error on failure.
	static std::unique_ptr<Bible> load(const QString &path, QString *error = nullptr);
	static std::unique_ptr<Bible> fromTsv(const QByteArray &data);
	static std::unique_ptr<Bible> fromJson(const QByteArray &data, QString *error = nullptr);
	static std::unique_ptr<Bible> fromXml(const QByteArray &data, QString *error = nullptr);

	const Book *book(int number) const;
	QString verse(int book, int chapter, int verse) const;
	int verseCount(int book, int chapter) const;
	QString bookName(int number) const;

	// All words must appear in the verse (case-insensitive). Also matches
	// the exact phrase first, so "Jesus wept" ranks John 11:35 on top.
	QVector<Hit> search(const QString &words, int limit = 200) const;

	int verseTotal() const;

private:
	void finish(); // assigns numbers, sorts books
};

QString formatRef(const QString &bookName, int chapter, int from, int to);

} // namespace ww
