/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "songs.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace ww {

QString Section::shortName() const
{
	static const QRegularExpression re("^\\s*([A-Za-z\\-]+)\\s*(\\d*)");
	auto m = re.match(name);
	if (!m.hasMatch())
		return name.left(2);
	QString word = m.captured(1).toLower();
	QString num = m.captured(2);
	QString abbr;
	if (word == "verse")
		abbr = "V";
	else if (word == "chorus" || word == "refrain")
		abbr = "C";
	else if (word == "pre-chorus" || word == "prechorus")
		abbr = "PC";
	else if (word == "bridge")
		abbr = "B";
	else if (word == "tag")
		abbr = "T";
	else if (word == "intro")
		abbr = "I";
	else if (word == "outro" || word == "ending")
		abbr = "E";
	else
		abbr = m.captured(1).left(2);
	return abbr + num;
}

Song parseSong(const QString &input, const QString &fallbackTitle)
{
	Song song;
	QString text = input;
	text.remove(QChar(0xFEFF));
	text.replace("\r\n", "\n").replace('\r', '\n');
	const QStringList lines = text.split('\n');

	static const QRegularExpression meta("^(title|author|copyright|ccli)\\s*:\\s*(.*)$",
					     QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression label("^\\[(.+)\\]$|^#\\s*(.+)$");

	bool header = true;
	QString pendingName;
	Section cur;
	int unnamed = 0;

	auto flush = [&]() {
		if (cur.lines.isEmpty())
			return;
		if (cur.name.isEmpty())
			cur.name = QString("Verse %1").arg(++unnamed);
		song.sections.push_back(cur);
		cur = Section();
	};

	for (const QString &raw : lines) {
		const QString line = raw.trimmed();
		if (header) {
			auto m = meta.match(line);
			if (m.hasMatch()) {
				const QString key = m.captured(1).toLower();
				if (key == "title")
					song.title = m.captured(2).trimmed();
				else if (key == "author")
					song.author = m.captured(2).trimmed();
				continue;
			}
		}
		if (line.isEmpty()) {
			header = false;
			QString keep = cur.name;
			bool hadLines = !cur.lines.isEmpty();
			flush();
			if (!hadLines)
				cur.name = keep; // label followed by blank line
			continue;
		}
		header = false;
		auto lm = label.match(line);
		if (lm.hasMatch()) {
			flush();
			cur.name = (lm.captured(1).isEmpty() ? lm.captured(2) : lm.captured(1)).trimmed();
			continue;
		}
		cur.lines << line;
	}
	flush();
	if (song.title.isEmpty())
		song.title = fallbackTitle;
	return song;
}

QVector<Slide> Song::slides(int linesPerSlide) const
{
	QVector<Slide> out;
	for (int s = 0; s < sections.size(); s++) {
		const QStringList &ls = sections[s].lines;
		if (linesPerSlide <= 0) {
			out.push_back({s, ls.join('\n')});
			continue;
		}
		for (int i = 0; i < ls.size(); i += linesPerSlide)
			out.push_back({s, ls.mid(i, linesPerSlide).join('\n')});
	}
	return out;
}

bool Song::matches(const QString &query) const
{
	const QString q = query.simplified();
	if (q.isEmpty())
		return true;
	if (title.contains(q, Qt::CaseInsensitive) || author.contains(q, Qt::CaseInsensitive))
		return true;
	for (const Section &s : sections)
		for (const QString &l : s.lines)
			if (l.contains(q, Qt::CaseInsensitive))
				return true;
	return false;
}

QString Song::toText() const
{
	QString t;
	t += "Title: " + title + "\n";
	if (!author.isEmpty())
		t += "Author: " + author + "\n";
	for (const Section &s : sections) {
		t += "\n[" + s.name + "]\n";
		t += s.lines.join('\n') + "\n";
	}
	return t;
}

QVector<Song> loadSongLibrary(const QString &dir)
{
	QVector<Song> songs;
	QDir d(dir);
	const QStringList files = d.entryList({"*.txt", "*.TXT"}, QDir::Files);
	for (const QString &f : files) {
		QFile file(d.filePath(f));
		if (!file.open(QIODevice::ReadOnly))
			continue;
		Song s = parseSong(QString::fromUtf8(file.readAll()), QFileInfo(f).completeBaseName());
		s.path = d.filePath(f);
		if (!s.sections.isEmpty())
			songs.push_back(s);
	}
	std::sort(songs.begin(), songs.end(),
		  [](const Song &a, const Song &b) { return a.title.compare(b.title, Qt::CaseInsensitive) < 0; });
	return songs;
}

QString songFileName(const QString &title)
{
	QString n;
	for (QChar c : title.trimmed())
		n += (c.isLetterOrNumber() || c == ' ' || c == '-' || c == '\'' || c == ',') ? c : QChar('_');
	n = n.simplified();
	if (n.isEmpty())
		n = "Untitled";
	return n.left(80) + ".txt";
}

} // namespace ww
