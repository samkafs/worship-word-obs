/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include "bible.hpp"
#include "card.hpp"
#include "songs.hpp"

#include <QLabel>
#include <QMap>
#include <QStyledItemDelegate>
#include <QWidget>
#include <memory>

class QComboBox;
class QHBoxLayout;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTabWidget;
class QTimer;
class QToolButton;
class QTreeWidget;

namespace ww {

struct DockPaths {
	QString songs;
	QString bibles;
	QString settingsFile;
};

// A list item drawn as a small card: grey label on top, wrapped text below,
// and a red LIVE tag on the item that is on screen.
class CardItemDelegate : public QStyledItemDelegate {
public:
	enum Roles { LabelRole = Qt::UserRole + 1, LiveRole };
	explicit CardItemDelegate(QListWidget *view);
	void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;
	QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;

private:
	QListWidget *view_;
};

// Shows a card exactly as the Lower Third source would draw it.
class CardPreview : public QWidget {
	Q_OBJECT
public:
	CardPreview(Channel ch, const QString &caption, QWidget *parent = nullptr);
	void setContent(const CardContent &c, bool live);
	void refresh();

protected:
	void paintEvent(QPaintEvent *) override;
	void resizeEvent(QResizeEvent *) override;

private:
	Channel channel_;
	QString caption_;
	CardContent content_;
	bool live_ = false;
	QImage image_;
};

class WorshipTab;
class WordTab;

class Dock : public QWidget {
	Q_OBJECT
public:
	explicit Dock(const DockPaths &paths, QWidget *parent = nullptr);
	~Dock() override;

	// Hotkey actions, routed to the visible tab
	void next();
	void prev();
	void show();
	void clear();
	void blank();

	void saveSettings();
	void refreshPreviews();

private:
	DockPaths paths_;
	QString styleSignature_;
	QTabWidget *tabs_;
	WorshipTab *worship_;
	WordTab *word_;
};

class WorshipTab : public QWidget {
	Q_OBJECT
public:
	WorshipTab(Dock *dock, const QString &songsDir);
	void next();
	void prev();
	void showSelected();
	void clear();
	void blank();
	int linesPerSlide() const;
	void setLinesPerSlide(int n);
	bool oneKey = false;
	void refreshPreviews();

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override;

private:
	void reloadLibrary(const QString &selectPath = QString());
	void filterLibrary();
	void selectSong();
	void rebuildSlides();
	void updatePreview();
	void updateOnAir();
	void markLive();
	CardContent contentFor(int slide) const;
	void editSong(int index);
	void importSongs();
	void deleteSong();

	Dock *dock_;
	QString dir_;
	QVector<Song> songs_;
	int song_ = -1;
	QVector<Slide> slides_;

	// what is on air
	QString liveSongPath_;
	int liveSlide_ = -1;
	CardContent liveContent_;
	bool blanked_ = false;

	QLineEdit *search_;
	QToolButton *gear_;
	QLabel *libLabel_;
	QTreeWidget *library_;
	QWidget *chips_;
	QHBoxLayout *chipsLayout_;
	QComboBox *lines_;
	QListWidget *slideList_;
	CardPreview *preview_;
	CardPreview *onAir_;
	QPushButton *showBtn_;
	QPushButton *blankBtn_;
};

class WordTab : public QWidget {
	Q_OBJECT
public:
	WordTab(Dock *dock, const QString &biblesDir);
	void next();
	void prev();
	void showSelected();
	void clear();
	QString primaryId() const;
	QString secondaryId() const;
	void setVersions(const QString &primary, const QString &secondary);
	bool oneKey = false;
	void refreshPreviews();

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override;

private:
	void reloadBibles();
	Bible *bible(const QString &id);
	void resolve();
	void loadChapter(int book, int chapter, int from, int to);
	void showResults(const QVector<Hit> &hits);
	void updatePreview();
	void markLive();
	CardContent contentForSelection(QString *key) const;
	void importBible();
	void move(int delta);

	Dock *dock_;
	QString dir_;
	QMap<QString, QString> files_; // id -> path
	mutable QMap<QString, std::shared_ptr<Bible>> loaded_;

	QString liveKey_;
	CardContent liveContent_;

	QLineEdit *search_;
	QToolButton *gear_;
	QComboBox *primary_;
	QComboBox *secondary_;
	QLabel *listLabel_;
	QListWidget *verses_;
	CardPreview *preview_;
	CardPreview *onAir_;
	QPushButton *showBtn_;
	QTimer *debounce_;
};

} // namespace ww
