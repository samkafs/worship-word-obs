/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "bible.hpp"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <algorithm>

namespace ww {

const QStringList &canonicalBookNames()
{
	static const QStringList names = {"Genesis",
					  "Exodus",
					  "Leviticus",
					  "Numbers",
					  "Deuteronomy",
					  "Joshua",
					  "Judges",
					  "Ruth",
					  "1 Samuel",
					  "2 Samuel",
					  "1 Kings",
					  "2 Kings",
					  "1 Chronicles",
					  "2 Chronicles",
					  "Ezra",
					  "Nehemiah",
					  "Esther",
					  "Job",
					  "Psalms",
					  "Proverbs",
					  "Ecclesiastes",
					  "Song of Solomon",
					  "Isaiah",
					  "Jeremiah",
					  "Lamentations",
					  "Ezekiel",
					  "Daniel",
					  "Hosea",
					  "Joel",
					  "Amos",
					  "Obadiah",
					  "Jonah",
					  "Micah",
					  "Nahum",
					  "Habakkuk",
					  "Zephaniah",
					  "Haggai",
					  "Zechariah",
					  "Malachi",
					  "Matthew",
					  "Mark",
					  "Luke",
					  "John",
					  "Acts",
					  "Romans",
					  "1 Corinthians",
					  "2 Corinthians",
					  "Galatians",
					  "Ephesians",
					  "Philippians",
					  "Colossians",
					  "1 Thessalonians",
					  "2 Thessalonians",
					  "1 Timothy",
					  "2 Timothy",
					  "Titus",
					  "Philemon",
					  "Hebrews",
					  "James",
					  "1 Peter",
					  "2 Peter",
					  "1 John",
					  "2 John",
					  "3 John",
					  "Jude",
					  "Revelation"};
	return names;
}

static QString norm(QString s)
{
	s = s.toLower();
	// Roman numerals and words at the start: "II Kings", "First John"
	static const QRegularExpression roman("^(iii|ii|i|first|second|third|1st|2nd|3rd)\\s+");
	auto m = roman.match(s);
	if (m.hasMatch()) {
		const QString r = m.captured(1);
		QString n = (r == "iii" || r == "third" || r == "3rd")   ? "3"
			    : (r == "ii" || r == "second" || r == "2nd") ? "2"
									 : "1";
		s = n + s.mid(m.capturedLength());
	}
	QString out;
	for (QChar c : s)
		if (c.isLetterOrNumber())
			out += c;
	return out;
}

static const QHash<QString, int> &aliases()
{
	static const QHash<QString, int> a = {
		{"gn", 1},           {"ex", 2},           {"lv", 3},    {"nm", 4},    {"dt", 5},    {"jsh", 6},
		{"jdg", 7},          {"jg", 7},           {"rt", 8},    {"ps", 19},   {"psa", 19},  {"psalm", 19},
		{"pss", 19},         {"pr", 20},          {"prv", 20},  {"qoh", 21},  {"song", 22}, {"sos", 22},
		{"songofsongs", 22}, {"canticles", 22},   {"is", 23},   {"jer", 24},  {"ezk", 26},  {"dn", 27},
		{"hos", 28},         {"jl", 29},          {"am", 30},   {"ob", 31},   {"jon", 32},  {"mic", 33},
		{"hab", 35},         {"zep", 36},         {"hg", 37},   {"zec", 38},  {"mt", 40},   {"mk", 41},
		{"mrk", 41},         {"lk", 42},          {"jn", 43},   {"jhn", 43},  {"rm", 45},   {"php", 50},
		{"phil", 50},        {"phm", 57},         {"phlm", 57}, {"jas", 59},  {"jm", 59},   {"jud", 65},
		{"rev", 66},         {"revelations", 66}, {"1jn", 62},  {"2jn", 63},  {"3jn", 64},  {"1sam", 9},
		{"2sam", 10},        {"1kgs", 11},        {"2kgs", 12}, {"1chr", 13}, {"2chr", 14}, {"1thess", 52},
		{"2thess", 53},      {"1tim", 54},        {"2tim", 55}, {"1pet", 60}, {"2pet", 61}, {"1pt", 60},
		{"2pt", 61}};
	return a;
}

int findBookNumber(const QString &name, const QVector<Book> *extra)
{
	const QString key = norm(name);
	if (key.isEmpty())
		return 0;
	const QStringList &canon = canonicalBookNames();
	for (int i = 0; i < canon.size(); i++)
		if (norm(canon[i]) == key)
			return i + 1;
	if (extra)
		for (const Book &b : *extra)
			if (b.number > 0 && norm(b.name) == key)
				return b.number;
	auto it = aliases().find(key);
	if (it != aliases().end())
		return it.value();

	// Unique prefix: "gen", "matt", "1cor", "rom"
	int hit = 0;
	auto consider = [&](const QString &n, int number) {
		if (norm(n).startsWith(key)) {
			if (hit && hit != number)
				hit = -1;
			else if (hit == 0)
				hit = number;
		}
	};
	for (int i = 0; i < canon.size() && hit >= 0; i++)
		consider(canon[i], i + 1);
	if (extra)
		for (const Book &b : *extra)
			if (b.number > 0 && hit >= 0)
				consider(b.name, b.number);
	return hit > 0 ? hit : 0;
}

Ref parseReference(const QString &text, const QVector<Book> *extra)
{
	Ref r;
	QString t = text.trimmed();
	t.replace(QChar(0x2013), '-').replace(QChar(0x2014), '-');
	// <book> <chapter>[(:|.| )<verse>[-<verse>]]
	static const QRegularExpression re("^((?:[1-3]|i{1,3}|first|second|third)?\\s*[^\\d\\s][^\\d]*?)\\s*(\\d+)"
					   "(?:\\s*[:.\\s]\\s*(\\d+)(?:\\s*-\\s*(\\d+))?)?\\s*$",
					   QRegularExpression::CaseInsensitiveOption);
	auto m = re.match(t);
	if (!m.hasMatch())
		return r;
	int book = findBookNumber(m.captured(1), extra);
	if (!book)
		return r;
	r.book = book;
	r.chapter = m.captured(2).toInt();
	if (!m.captured(3).isEmpty()) {
		r.verseFrom = m.captured(3).toInt();
		r.verseTo = m.captured(4).isEmpty() ? r.verseFrom : m.captured(4).toInt();
		if (r.verseTo < r.verseFrom)
			std::swap(r.verseFrom, r.verseTo);
	}
	return r;
}

QString formatRef(const QString &bookName, int chapter, int from, int to)
{
	QString s = QString("%1 %2").arg(bookName).arg(chapter);
	if (from > 0) {
		s += QString(":%1").arg(from);
		if (to > from)
			s += QString("-%1").arg(to);
	}
	return s;
}

// ---------------------------------------------------------------------------

static Book &bookFor(QVector<Book> &books, QHash<QString, int> &index, const QString &name, int number)
{
	const QString key = number > 0 ? QString("#%1").arg(number) : "n:" + name;
	auto it = index.find(key);
	if (it != index.end())
		return books[it.value()];
	Book b;
	b.number = number;
	b.name = name;
	books.push_back(b);
	index.insert(key, int(books.size()) - 1);
	return books.back();
}

static void putVerse(Book &b, int chapter, int verse, const QString &text)
{
	if (chapter < 1 || verse < 1 || chapter > 200 || verse > 250)
		return;
	if (b.chapters.size() < chapter)
		b.chapters.resize(chapter);
	QStringList &c = b.chapters[chapter - 1];
	while (c.size() < verse)
		c.append(QString());
	c[verse - 1] = text.simplified();
}

void Bible::finish()
{
	// Give every book a canonical number: by name if possible, else by position.
	for (int i = 0; i < books.size(); i++) {
		Book &b = books[i];
		if (b.number <= 0)
			b.number = findBookNumber(b.name);
		if (b.number <= 0 && books.size() == 66)
			b.number = i + 1;
		if (b.name.isEmpty() && b.number > 0 && b.number <= 66)
			b.name = canonicalBookNames()[b.number - 1];
	}
	std::stable_sort(books.begin(), books.end(), [](const Book &a, const Book &b) {
		return (a.number > 0 ? a.number : 999) < (b.number > 0 ? b.number : 999);
	});
}

std::unique_ptr<Bible> Bible::fromTsv(const QByteArray &data)
{
	auto bible = std::make_unique<Bible>();
	QHash<QString, int> index;
	const QList<QByteArray> lines = data.split('\n');
	for (const QByteArray &raw : lines) {
		QString line = QString::fromUtf8(raw);
		if (line.endsWith('\r'))
			line.chop(1);
		const QStringList f = line.split('\t');
		if (f.size() < 4)
			continue;
		bool ok1, ok2;
		int c = f[1].toInt(&ok1), v = f[2].toInt(&ok2);
		if (!ok1 || !ok2)
			continue;
		const QString name = f[0].trimmed().remove(QChar(0xFEFF));
		Book &b = bookFor(bible->books, index, name, 0);
		putVerse(b, c, v, f.mid(3).join('\t'));
	}
	bible->finish();
	return bible;
}

static int intOf(const QJsonValue &v)
{
	return v.isString() ? v.toString().toInt() : v.toInt();
}

static QString firstString(const QJsonObject &o, std::initializer_list<const char *> keys)
{
	for (const char *k : keys)
		if (o.contains(k))
			return o.value(k).isString() ? o.value(k).toString() : QString::number(o.value(k).toInt());
	return QString();
}

std::unique_ptr<Bible> Bible::fromJson(const QByteArray &data, QString *error)
{
	QJsonParseError pe;
	QByteArray d = data;
	if (d.startsWith("\xEF\xBB\xBF"))
		d.remove(0, 3);
	QJsonDocument doc = QJsonDocument::fromJson(d, &pe);
	if (doc.isNull()) {
		if (error)
			*error = "JSON error: " + pe.errorString();
		return nullptr;
	}
	auto bible = std::make_unique<Bible>();
	QHash<QString, int> index;

	QJsonArray arr;
	if (doc.isArray()) {
		arr = doc.array();
	} else {
		QJsonObject o = doc.object();
		bible->name = firstString(o, {"translation", "name", "title"});
		if (o.value("books").isArray())
			arr = o.value("books").toArray();
		else if (o.value("verses").isArray())
			arr = o.value("verses").toArray();
		else if (o.value("resultset").toObject().value("row").isArray())
			arr = o.value("resultset").toObject().value("row").toArray();
	}

	int position = 0;
	for (const QJsonValue item : arr) {
		const QJsonObject o = item.toObject();
		position++;
		if (o.contains("chapters")) {
			// Book with chapters: [["v1","v2"], ...] or [{chapter, verses:[{verse,text}]}]
			QString name = firstString(o, {"name", "book", "book_name"});
			int number = o.contains("number")        ? intOf(o.value("number"))
				     : o.contains("book_number") ? intOf(o.value("book_number"))
								 : 0;
			Book &b =
				bookFor(bible->books, index, name.isEmpty() ? QString::number(position) : name, number);
			const QJsonArray chapters = o.value("chapters").toArray();
			for (int ci = 0; ci < chapters.size(); ci++) {
				const QJsonValue cv = chapters[ci];
				if (cv.isArray()) {
					const QJsonArray verses = cv.toArray();
					for (int vi = 0; vi < verses.size(); vi++)
						putVerse(b, ci + 1, vi + 1, verses[vi].toString());
				} else {
					const QJsonObject co = cv.toObject();
					int c = co.contains("chapter") ? intOf(co.value("chapter")) : ci + 1;
					const QJsonArray verses = co.value("verses").toArray();
					for (int vi = 0; vi < verses.size(); vi++) {
						const QJsonValue vv = verses[vi];
						if (vv.isString()) {
							putVerse(b, c, vi + 1, vv.toString());
						} else {
							const QJsonObject vo = vv.toObject();
							int v = vo.contains("verse") ? intOf(vo.value("verse"))
										     : vi + 1;
							putVerse(b, c, v, vo.value("text").toString());
						}
					}
				}
			}
		} else if (o.contains("field")) {
			// scrollmapper: {"field":[id, book, chapter, verse, text]}
			const QJsonArray f = o.value("field").toArray();
			if (f.size() >= 5) {
				int bn = intOf(f[1]);
				Book &b = bookFor(bible->books, index, QString(), bn);
				putVerse(b, intOf(f[2]), intOf(f[3]), f[4].toString());
			}
		} else {
			// Flat verse: {book|book_name|b, chapter|c, verse|v, text|t}
			QString name = firstString(o, {"book_name", "book", "b"});
			bool isNum = false;
			int bn = name.toInt(&isNum);
			if (o.contains("book_number"))
				bn = intOf(o.value("book_number")), isNum = true;
			Book &b = bookFor(bible->books, index, isNum ? QString() : name, isNum ? bn : 0);
			if (!isNum && b.name.isEmpty())
				b.name = name;
			int c = intOf(o.contains("chapter") ? o.value("chapter") : o.value("c"));
			int v = intOf(o.contains("verse") ? o.value("verse") : o.value("v"));
			QString t = o.contains("text") ? o.value("text").toString() : o.value("t").toString();
			putVerse(b, c, v, t);
		}
	}
	bible->finish();
	if (bible->verseTotal() == 0) {
		if (error)
			*error = "No verses found. Supported JSON layouts are listed in the README.";
		return nullptr;
	}
	return bible;
}

std::unique_ptr<Bible> Bible::fromXml(const QByteArray &data, QString *error)
{
	auto bible = std::make_unique<Bible>();
	QHash<QString, int> index;
	QXmlStreamReader xml(data);
	Book *book = nullptr;
	int chapter = 0, verse = 0;
	QString verseText;
	bool inVerse = false, inTitle = false;

	auto attr = [&](std::initializer_list<const char *> names) -> QString {
		for (const char *n : names) {
			for (const QXmlStreamAttribute &a : xml.attributes())
				if (a.name().toString().compare(n, Qt::CaseInsensitive) == 0)
					return a.value().toString();
		}
		return QString();
	};

	while (!xml.atEnd()) {
		xml.readNext();
		if (xml.isStartElement()) {
			const QString n = xml.name().toString().toLower();
			if (n == "xmlbible" || n == "bible") {
				QString t = attr({"biblename", "translation", "name"});
				if (!t.isEmpty())
					bible->name = t;
			} else if (n == "title" && bible->name.isEmpty()) {
				inTitle = true;
			} else if (n == "biblebook" || n == "b" || n == "book") {
				QString num = attr({"bnumber", "number"});
				QString name = attr({"bname", "n", "name"});
				bool isNum = false;
				int bn = num.toInt(&isNum);
				if (!isNum) {
					bn = name.toInt(&isNum);
					if (isNum)
						name.clear();
				}
				book = &bookFor(bible->books, index, name.isEmpty() ? QString() : name, isNum ? bn : 0);
				if (book->name.isEmpty() && !name.isEmpty())
					book->name = name;
				chapter = 0;
			} else if (n == "chapter" || n == "c") {
				QString c = attr({"cnumber", "number", "n"});
				chapter = c.isEmpty() ? chapter + 1 : c.toInt();
				verse = 0;
			} else if (n == "vers" || n == "v" || n == "verse") {
				QString v = attr({"vnumber", "number", "n"});
				verse = v.isEmpty() ? verse + 1 : v.toInt();
				verseText.clear();
				inVerse = true;
			}
		} else if (xml.isCharacters()) {
			if (inVerse)
				verseText += xml.text();
			else if (inTitle)
				bible->name += xml.text().toString().trimmed();
		} else if (xml.isEndElement()) {
			const QString n = xml.name().toString().toLower();
			if (n == "vers" || n == "v" || n == "verse") {
				if (book)
					putVerse(*book, chapter, verse, verseText);
				inVerse = false;
			} else if (n == "title") {
				inTitle = false;
			}
		}
	}
	if (xml.hasError() && bible->verseTotal() == 0) {
		if (error)
			*error = "XML error: " + xml.errorString();
		return nullptr;
	}
	bible->finish();
	if (bible->verseTotal() == 0) {
		if (error)
			*error = "No verses found. Supported XML layouts: Zefania, OpenSong, Beblia.";
		return nullptr;
	}
	return bible;
}

std::unique_ptr<Bible> Bible::load(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		if (error)
			*error = "Cannot open " + path;
		return nullptr;
	}
	const QByteArray data = f.readAll();
	const QString ext = QFileInfo(path).suffix().toLower();
	std::unique_ptr<Bible> b;
	if (ext == "json")
		b = fromJson(data, error);
	else if (ext == "xml")
		b = fromXml(data, error);
	else
		b = fromTsv(data);
	if (!b)
		return nullptr;
	if (b->verseTotal() == 0) {
		if (error)
			*error = "No verses found in " + QFileInfo(path).fileName();
		return nullptr;
	}
	b->id = QFileInfo(path).completeBaseName();
	if (b->id.compare("KJV", Qt::CaseInsensitive) == 0 && b->name.isEmpty())
		b->name = "King James Version (KJV)";
	if (b->name.isEmpty())
		b->name = b->id;
	else if (!b->name.contains(b->id))
		b->name += " (" + b->id + ")";
	return b;
}

const Book *Bible::book(int number) const
{
	for (const Book &b : books)
		if (b.number == number)
			return &b;
	return nullptr;
}

QString Bible::verse(int bk, int chapter, int v) const
{
	const Book *b = book(bk);
	if (!b || chapter < 1 || chapter > b->chapters.size())
		return QString();
	const QStringList &c = b->chapters[chapter - 1];
	return (v >= 1 && v <= c.size()) ? c[v - 1] : QString();
}

int Bible::verseCount(int bk, int chapter) const
{
	const Book *b = book(bk);
	if (!b || chapter < 1 || chapter > b->chapters.size())
		return 0;
	return int(b->chapters[chapter - 1].size());
}

QString Bible::bookName(int number) const
{
	const Book *b = book(number);
	if (b && !b->name.isEmpty())
		return b->name;
	return (number >= 1 && number <= 66) ? canonicalBookNames()[number - 1] : QString();
}

int Bible::verseTotal() const
{
	int n = 0;
	for (const Book &b : books)
		for (const QStringList &c : b.chapters)
			n += c.size();
	return n;
}

QVector<Hit> Bible::search(const QString &query, int limit) const
{
	QVector<Hit> exact, all;
	const QString phrase = query.simplified();
	if (phrase.size() < 2)
		return {};
	const QStringList words = phrase.split(' ', Qt::SkipEmptyParts);
	for (const Book &b : books) {
		for (int c = 0; c < b.chapters.size(); c++) {
			const QStringList &vs = b.chapters[c];
			for (int v = 0; v < vs.size(); v++) {
				const QString &t = vs[v];
				if (t.contains(phrase, Qt::CaseInsensitive)) {
					if (exact.size() < limit)
						exact.push_back({b.number, c + 1, v + 1});
					continue;
				}
				if (words.size() < 2 || all.size() >= limit)
					continue;
				bool ok = true;
				for (const QString &w : words)
					if (!t.contains(w, Qt::CaseInsensitive)) {
						ok = false;
						break;
					}
				if (ok)
					all.push_back({b.number, c + 1, v + 1});
			}
		}
	}
	exact += all;
	if (exact.size() > limit)
		exact.resize(limit);
	return exact;
}

} // namespace ww
