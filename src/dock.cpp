/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "dock.hpp"
#include "lower-third.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>

#include <QAction>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDateTime>
#include <QDir>
#include <QSet>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>
#include <cstring>

namespace ww {

namespace {

constexpr int BookRole = Qt::UserRole + 10;
constexpr int ChapterRole = Qt::UserRole + 11;
constexpr int VerseRole = Qt::UserRole + 12;
constexpr int SlideRole = Qt::UserRole + 13;

QLabel *sectionLabel(const QString &text)
{
	auto *l = new QLabel(text);
	QFont f = l->font();
	f.setBold(true);
	f.setPointSizeF(f.pointSizeF() * 0.85);
	f.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
	l->setFont(f);
	QPalette pal = l->palette();
	pal.setColor(QPalette::WindowText, pal.color(QPalette::PlaceholderText));
	l->setPalette(pal);
	return l;
}

QLabel *hintLabel(const QString &text)
{
	auto *l = new QLabel(text);
	QFont f = l->font();
	f.setPointSizeF(f.pointSizeF() * 0.85);
	l->setFont(f);
	l->setAlignment(Qt::AlignCenter);
	l->setWordWrap(true);
	QPalette pal = l->palette();
	pal.setColor(QPalette::WindowText, pal.color(QPalette::PlaceholderText));
	l->setPalette(pal);
	return l;
}

// Style of the first Lower Third source of this kind, or its defaults.
CardStyle styleFor(Channel ch)
{
	const char *id = ch == Channel::Lyrics ? WW_LYRICS_SOURCE_ID : WW_SCRIPTURE_SOURCE_ID;
	struct Ctx {
		const char *id;
		obs_data_t *settings = nullptr;
	} ctx{id};
	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			auto *c = static_cast<Ctx *>(param);
			if (strcmp(obs_source_get_unversioned_id(src), c->id) == 0) {
				c->settings = obs_source_get_settings(src);
				return false;
			}
			return true;
		},
		&ctx);
	if (!ctx.settings)
		ctx.settings = obs_get_source_defaults(id);
	CardStyle st = ww_style_from_settings(ctx.settings);
	obs_data_release(ctx.settings);
	return st;
}

bool sourceExists(const char *id)
{
	bool found = false;
	struct Ctx {
		const char *id;
		bool *found;
	} ctx{id, &found};
	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			auto *c = static_cast<Ctx *>(param);
			if (strcmp(obs_source_get_unversioned_id(src), c->id) == 0) {
				*c->found = true;
				return false;
			}
			return true;
		},
		&ctx);
	return found;
}

void addSourceToCurrentScene(const char *id, const char *name)
{
	obs_source_t *sceneSource = obs_frontend_get_current_scene();
	if (!sceneSource)
		return;
	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	obs_source_t *src = obs_get_source_by_name(name);
	if (!src)
		src = obs_source_create(id, name, nullptr, nullptr);
	if (src && scene)
		obs_scene_add(scene, src);
	obs_source_release(src);
	obs_source_release(sceneSource);
}

} // namespace

// ---------------------------------------------------------------------------
// CardItemDelegate

CardItemDelegate::CardItemDelegate(QListWidget *view) : QStyledItemDelegate(view), view_(view) {}

static QFont smallFont(const QFont &base)
{
	QFont f = base;
	f.setPointSizeF(base.pointSizeF() * 0.78);
	f.setBold(true);
	f.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
	return f;
}

QSize CardItemDelegate::sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
	const int w = std::max(80, view_->viewport()->width() - 12);
	const QString label = idx.data(LabelRole).toString();
	const QString text = idx.data(Qt::DisplayRole).toString();
	QFontMetrics lfm(smallFont(opt.font));
	QFontMetrics tfm(opt.font);
	int h = 14;
	if (!label.isEmpty())
		h += lfm.height() + 3;
	h += tfm.boundingRect(QRect(0, 0, w - 20, 10000), Qt::TextWordWrap, text).height();
	return QSize(w, h);
}

void CardItemDelegate::paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
	p->save();
	p->setRenderHint(QPainter::Antialiasing);
	const QRectF r = QRectF(opt.rect).adjusted(2, 2, -2, -2);
	const bool selected = opt.state & QStyle::State_Selected;
	const bool live = idx.data(LiveRole).toBool();
	const QPalette &pal = opt.palette;

	QPainterPath path;
	path.addRoundedRect(r, 6, 6);
	QColor bg = pal.color(QPalette::Base);
	bg = bg.lightness() < 128 ? bg.lighter(135) : bg.darker(104);
	if (opt.state & QStyle::State_MouseOver)
		bg = bg.lightness() < 128 ? bg.lighter(115) : bg.darker(104);
	p->fillPath(path, bg);
	if (selected) {
		p->setPen(QPen(pal.color(QPalette::Text), 1.5));
		p->drawPath(path);
	}

	int y = int(r.top()) + 6;
	const int x = int(r.left()) + 8;
	const int w = int(r.width()) - 16;
	const QString label = idx.data(LabelRole).toString();
	QFont lf = smallFont(opt.font);
	QFontMetrics lfm(lf);
	if (!label.isEmpty() || live) {
		p->setFont(lf);
		p->setPen(pal.color(QPalette::PlaceholderText));
		p->drawText(QRect(x, y, w, lfm.height()), Qt::AlignLeft | Qt::AlignVCenter, label.toUpper());
		if (live) {
			p->setPen(QColor(235, 60, 60));
			p->drawText(QRect(x, y, w, lfm.height()), Qt::AlignRight | Qt::AlignVCenter,
				    QString::fromUtf8("● LIVE"));
		}
		y += lfm.height() + 3;
	}
	p->setFont(opt.font);
	p->setPen(pal.color(QPalette::Text));
	p->drawText(QRect(x, y, w, int(r.bottom()) - y), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
		    idx.data(Qt::DisplayRole).toString());
	p->restore();
}

static QListWidget *makeCardList()
{
	auto *list = new QListWidget;
	list->setItemDelegate(new CardItemDelegate(list));
	list->setResizeMode(QListView::Adjust);
	list->setUniformItemSizes(false);
	list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->setMouseTracking(true);
	list->setFrameShape(QFrame::NoFrame);
	list->setSpacing(1);
	return list;
}

// ---------------------------------------------------------------------------
// CardPreview

CardPreview::CardPreview(Channel ch, const QString &caption, QWidget *parent)
	: QWidget(parent),
	  channel_(ch),
	  caption_(caption)
{
	setMinimumHeight(90);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void CardPreview::setContent(const CardContent &c, bool live)
{
	content_ = c;
	live_ = live;
	refresh();
}

void CardPreview::refresh()
{
	image_ = QImage();
	if (!content_.isEmpty()) {
		CardStyle st = styleFor(channel_);
		// Previews always show the card centred, at a readable width.
		st.position = CardStyle::Middle;
		st.widthPercent = 90;
		st.maxHeightPercent = 90;
		st.margin = 0;
		RenderedCard rc = renderCard(st, content_, QSize(1280, 720), live_);
		image_ = rc.image;
	}
	updateGeometry();
	update();
}

void CardPreview::resizeEvent(QResizeEvent *)
{
	update();
}

void CardPreview::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	const QRect r = rect().adjusted(1, 1, -1, -1);
	QPainterPath frame;
	frame.addRoundedRect(QRectF(r), 6, 6);
	p.fillPath(frame, QColor(0, 0, 0, 60));

	QFont f = font();
	f.setBold(true);
	f.setPointSizeF(f.pointSizeF() * 0.75);
	p.setFont(f);
	const bool onAir = live_ && !content_.isEmpty();
	p.setPen(onAir ? QColor(235, 60, 60) : palette().color(QPalette::PlaceholderText));
	p.drawText(r.adjusted(8, 4, -8, 0), Qt::AlignLeft | Qt::AlignTop,
		   onAir ? QString::fromUtf8("● ") + caption_ : caption_);

	if (image_.isNull())
		return;
	const QRect area = r.adjusted(6, 20, -6, -6);
	QSize s = image_.size().scaled(area.size(), Qt::KeepAspectRatio);
	QRect target(area.left() + (area.width() - s.width()) / 2, area.top() + (area.height() - s.height()) / 2,
		     s.width(), s.height());
	p.drawImage(target, image_);
}

// ---------------------------------------------------------------------------
// Dock

Dock::Dock(const DockPaths &paths, QWidget *parent) : QWidget(parent), paths_(paths)
{
	setMinimumWidth(300);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	tabs_ = new QTabWidget(this);
	tabs_->setDocumentMode(true);
	worship_ = new WorshipTab(this, paths.songs);
	word_ = new WordTab(this, paths.bibles);
	tabs_->addTab(worship_, obs_module_text("Tab.Worship"));
	tabs_->addTab(word_, obs_module_text("Tab.Word"));
	layout->addWidget(tabs_);

	// Restore settings
	obs_data_t *s = obs_data_create_from_json_file_safe(paths.settingsFile.toUtf8().constData(), "bak");
	if (s) {
		worship_->setLinesPerSlide((int)obs_data_get_int(s, "lines_per_slide"));
		const bool oneKey = obs_data_get_bool(s, "one_key");
		worship_->oneKey = word_->oneKey = oneKey;
		word_->setVersions(QString::fromUtf8(obs_data_get_string(s, "primary")),
				   QString::fromUtf8(obs_data_get_string(s, "secondary")));
		tabs_->setCurrentIndex((int)obs_data_get_int(s, "tab"));
		obs_data_release(s);
	}
	connect(tabs_, &QTabWidget::currentChanged, this, [this](int) { saveSettings(); });

	// Keep the dock previews in step with the Lower Third sources' styles.
	auto *styleTimer = new QTimer(this);
	styleTimer->setInterval(1500);
	connect(styleTimer, &QTimer::timeout, this, [this] {
		if (!isVisible())
			return;
		QString sig;
		obs_enum_sources(
			[](void *param, obs_source_t *src) {
				const char *id = obs_source_get_unversioned_id(src);
				if (strcmp(id, WW_LYRICS_SOURCE_ID) == 0 || strcmp(id, WW_SCRIPTURE_SOURCE_ID) == 0) {
					obs_data_t *d = obs_source_get_settings(src);
					*static_cast<QString *>(param) += QString::fromUtf8(obs_data_get_json(d));
					obs_data_release(d);
				}
				return true;
			},
			&sig);
		if (sig != styleSignature_) {
			styleSignature_ = sig;
			refreshPreviews();
		}
	});
	styleTimer->start();
}

Dock::~Dock() = default;

void Dock::saveSettings()
{
	obs_data_t *s = obs_data_create();
	obs_data_set_int(s, "lines_per_slide", worship_->linesPerSlide());
	obs_data_set_bool(s, "one_key", worship_->oneKey);
	obs_data_set_string(s, "primary", word_->primaryId().toUtf8().constData());
	obs_data_set_string(s, "secondary", word_->secondaryId().toUtf8().constData());
	obs_data_set_int(s, "tab", tabs_->currentIndex());
	obs_data_save_json_safe(s, paths_.settingsFile.toUtf8().constData(), "tmp", "bak");
	obs_data_release(s);
}

void Dock::refreshPreviews()
{
	worship_->refreshPreviews();
	word_->refreshPreviews();
}

void Dock::next()
{
	tabs_->currentIndex() == 0 ? worship_->next() : word_->next();
}
void Dock::prev()
{
	tabs_->currentIndex() == 0 ? worship_->prev() : word_->prev();
}
void Dock::show()
{
	tabs_->currentIndex() == 0 ? worship_->showSelected() : word_->showSelected();
}
void Dock::clear()
{
	tabs_->currentIndex() == 0 ? worship_->clear() : word_->clear();
}
void Dock::blank()
{
	if (tabs_->currentIndex() == 0)
		worship_->blank();
	else
		word_->clear();
}

// ---------------------------------------------------------------------------
// Shared bottom bar

static QWidget *controlBar(QPushButton **prev, QPushButton **show, QPushButton **blank, QPushButton **clear,
			   QPushButton **next)
{
	auto *bar = new QWidget;
	auto *h = new QHBoxLayout(bar);
	h->setContentsMargins(0, 0, 0, 0);
	h->setSpacing(4);
	*prev = new QPushButton;
	*next = new QPushButton;
	(*prev)->setIcon(bar->style()->standardIcon(QStyle::SP_ArrowLeft));
	(*next)->setIcon(bar->style()->standardIcon(QStyle::SP_ArrowRight));
	(*prev)->setToolTip("Back");
	(*next)->setToolTip("Next");
	*show = new QPushButton(obs_module_text("OnScreen"));
	*clear = new QPushButton(obs_module_text("Clear"));
	(*prev)->setFixedWidth(34);
	(*next)->setFixedWidth(34);
	QFont bf = (*show)->font();
	bf.setBold(true);
	(*show)->setFont(bf);
	h->addWidget(*prev);
	h->addWidget(*show, 3);
	if (blank) {
		*blank = new QPushButton(obs_module_text("Blank"));
		h->addWidget(*blank, 1);
	}
	h->addWidget(*clear, 1);
	h->addWidget(*next);
	for (QPushButton *b : {*prev, *show, *clear, *next})
		b->setFocusPolicy(Qt::NoFocus);
	if (blank)
		(*blank)->setFocusPolicy(Qt::NoFocus);
	return bar;
}

// ---------------------------------------------------------------------------
// WorshipTab

class SongDialog : public QDialog {
public:
	QLineEdit *title = new QLineEdit;
	QLineEdit *author = new QLineEdit;
	QPlainTextEdit *lyrics = new QPlainTextEdit;

	explicit SongDialog(QWidget *parent) : QDialog(parent)
	{
		setWindowTitle(obs_module_text("SongEditor"));
		resize(520, 620);
		auto *v = new QVBoxLayout(this);
		auto *form = new QFormLayout;
		form->addRow(obs_module_text("SongTitle"), title);
		form->addRow(obs_module_text("SongAuthor"), author);
		v->addLayout(form);
		auto *help = new QLabel(obs_module_text("SongHelp"));
		help->setWordWrap(true);
		help->setStyleSheet("color: palette(mid);");
		v->addWidget(help);
		v->addWidget(lyrics, 1);
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
		connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
		v->addWidget(buttons);
	}
};

WorshipTab::WorshipTab(Dock *dock, const QString &songsDir) : QWidget(dock), dock_(dock), dir_(songsDir)
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(2, 6, 2, 2);
	v->setSpacing(6);

	// Search + gear
	auto *top = new QHBoxLayout;
	search_ = new QLineEdit;
	search_->setPlaceholderText(obs_module_text("SearchSongs"));
	search_->setClearButtonEnabled(true);
	gear_ = new QToolButton;
	gear_->setText(QString::fromUtf8("⚙"));
	gear_->setPopupMode(QToolButton::InstantPopup);
	top->addWidget(search_, 1);
	top->addWidget(gear_);
	v->addLayout(top);

	// Library
	auto *libHead = new QHBoxLayout;
	libLabel_ = sectionLabel("LIBRARY");
	auto *importBtn = new QPushButton(obs_module_text("Import"));
	importBtn->setFocusPolicy(Qt::NoFocus);
	libHead->addWidget(libLabel_, 1);
	libHead->addWidget(importBtn);
	v->addLayout(libHead);

	library_ = new QTreeWidget;
	library_->setColumnCount(2);
	library_->setHeaderHidden(true);
	library_->setRootIsDecorated(false);
	library_->setFrameShape(QFrame::NoFrame);
	library_->header()->setStretchLastSection(false);
	library_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	library_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	library_->setMaximumHeight(150);
	v->addWidget(library_);

	// Slides header: chips + lines per slide
	auto *slideHead = new QHBoxLayout;
	slideHead->addWidget(sectionLabel("SLIDES"), 1);
	lines_ = new QComboBox;
	lines_->addItem(obs_module_text("Lines.Stanza"), 0);
	for (int i = 1; i <= 4; i++)
		lines_->addItem(QString::number(i) + (i == 1 ? " line" : " lines"), i);
	lines_->setFocusPolicy(Qt::NoFocus);
	slideHead->addWidget(lines_);
	v->addLayout(slideHead);

	chips_ = new QWidget;
	chipsLayout_ = new QHBoxLayout(chips_);
	chipsLayout_->setContentsMargins(0, 0, 0, 0);
	chipsLayout_->setSpacing(4);
	chipsLayout_->addStretch(1);
	v->addWidget(chips_);

	slideList_ = makeCardList();
	v->addWidget(slideList_, 3);

	preview_ = new CardPreview(Channel::Lyrics, "PREVIEW");
	onAir_ = new CardPreview(Channel::Lyrics, "ON AIR");
	v->addWidget(preview_, 1);
	v->addWidget(onAir_, 1);

	QPushButton *prevBtn, *clearBtn, *nextBtn;
	v->addWidget(controlBar(&prevBtn, &showBtn_, &blankBtn_, &clearBtn, &nextBtn));
	v->addWidget(hintLabel(obs_module_text("Hint.Worship")));

	// Gear menu
	auto *menu = new QMenu(gear_);
	menu->addAction(obs_module_text("NewSong"), this, [this] { editSong(-1); });
	menu->addAction(obs_module_text("EditSong"), this, [this] { editSong(song_); });
	menu->addAction(obs_module_text("DeleteSong"), this, [this] { deleteSong(); });
	menu->addSeparator();
	menu->addAction(obs_module_text("ImportSongs"), this, [this] { importSongs(); });
	menu->addAction(obs_module_text("OpenSongsFolder"), this,
			[this] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir_)); });
	menu->addAction(obs_module_text("ReloadSongs"), this, [this] { reloadLibrary(); });
	menu->addSeparator();
	QAction *one = menu->addAction(obs_module_text("OneKey"));
	one->setCheckable(true);
	connect(menu, &QMenu::aboutToShow, this, [this, one] { one->setChecked(oneKey); });
	connect(one, &QAction::toggled, this, [this](bool on) {
		oneKey = on;
		dock_->saveSettings();
	});
	menu->addAction(obs_module_text("AddLyricsSource"), this,
			[] { addSourceToCurrentScene(WW_LYRICS_SOURCE_ID, obs_module_text("LyricsLowerThird")); });
	gear_->setMenu(menu);

	connect(importBtn, &QPushButton::clicked, this, [this] { importSongs(); });
	connect(search_, &QLineEdit::textChanged, this, [this] { filterLibrary(); });
	connect(library_, &QTreeWidget::currentItemChanged, this, [this] { selectSong(); });
	connect(library_, &QTreeWidget::itemDoubleClicked, this, [this] { editSong(song_); });
	connect(lines_, &QComboBox::currentIndexChanged, this, [this] {
		rebuildSlides();
		dock_->saveSettings();
	});
	connect(slideList_, &QListWidget::currentRowChanged, this, [this] { updatePreview(); });
	connect(slideList_, &QListWidget::itemDoubleClicked, this, [this] { showSelected(); });
	connect(prevBtn, &QPushButton::clicked, this, [this] { prev(); });
	connect(nextBtn, &QPushButton::clicked, this, [this] { next(); });
	connect(showBtn_, &QPushButton::clicked, this, [this] { showSelected(); });
	connect(blankBtn_, &QPushButton::clicked, this, [this] { blank(); });
	connect(clearBtn, &QPushButton::clicked, this, [this] { clear(); });

	search_->installEventFilter(this);
	slideList_->installEventFilter(this);
	library_->installEventFilter(this);
	installEventFilter(this);

	reloadLibrary();
}

int WorshipTab::linesPerSlide() const
{
	return lines_->currentData().toInt();
}

void WorshipTab::setLinesPerSlide(int n)
{
	const int i = lines_->findData(n);
	if (i >= 0)
		lines_->setCurrentIndex(i);
}

void WorshipTab::reloadLibrary(const QString &selectPath)
{
	const QString keep = selectPath.isEmpty() && song_ >= 0 && song_ < songs_.size() ? songs_[song_].path
											 : selectPath;
	songs_ = loadSongLibrary(dir_);
	library_->clear();
	QTreeWidgetItem *select = nullptr;
	for (int i = 0; i < songs_.size(); i++) {
		auto *item = new QTreeWidgetItem({songs_[i].title, songs_[i].author});
		item->setData(0, Qt::UserRole, i);
		QColor authorColor = palette().color(QPalette::Text);
		authorColor.setAlphaF(0.55f);
		item->setForeground(1, authorColor);
		library_->addTopLevelItem(item);
		if (songs_[i].path == keep)
			select = item;
	}
	song_ = -1;
	filterLibrary();
	if (!select && library_->topLevelItemCount() > 0)
		select = library_->topLevelItem(0);
	if (select)
		library_->setCurrentItem(select);
	else
		rebuildSlides();
}

void WorshipTab::filterLibrary()
{
	const QString q = search_->text();
	int shown = 0;
	QTreeWidgetItem *firstShown = nullptr;
	for (int i = 0; i < library_->topLevelItemCount(); i++) {
		QTreeWidgetItem *it = library_->topLevelItem(i);
		const bool ok = songs_[it->data(0, Qt::UserRole).toInt()].matches(q);
		it->setHidden(!ok);
		if (ok) {
			shown++;
			if (!firstShown)
				firstShown = it;
		}
	}
	libLabel_->setText(QString("LIBRARY · %1").arg(shown));
	if (!q.isEmpty() && firstShown && (!library_->currentItem() || library_->currentItem()->isHidden()))
		library_->setCurrentItem(firstShown);
}

void WorshipTab::selectSong()
{
	QTreeWidgetItem *it = library_->currentItem();
	song_ = it ? it->data(0, Qt::UserRole).toInt() : -1;
	rebuildSlides();
}

void WorshipTab::rebuildSlides()
{
	slideList_->clear();
	slides_.clear();
	while (QLayoutItem *li = chipsLayout_->takeAt(0)) {
		delete li->widget();
		delete li;
	}
	if (song_ >= 0 && song_ < songs_.size()) {
		const Song &s = songs_[song_];
		slides_ = s.slides(linesPerSlide());
		int lastSection = -1;
		for (int i = 0; i < slides_.size(); i++) {
			auto *item = new QListWidgetItem(slides_[i].text);
			if (slides_[i].section != lastSection) {
				item->setData(CardItemDelegate::LabelRole, s.sections[slides_[i].section].name);
				lastSection = slides_[i].section;

				auto *chip = new QPushButton(s.sections[slides_[i].section].shortName());
				chip->setFocusPolicy(Qt::NoFocus);
				chip->setFixedHeight(24);
				chip->setMinimumWidth(34);
				chip->setToolTip(s.sections[slides_[i].section].name);
				connect(chip, &QPushButton::clicked, this, [this, i] {
					slideList_->setCurrentRow(i);
					slideList_->scrollToItem(slideList_->item(i), QAbstractItemView::PositionAtTop);
					if (oneKey)
						showSelected();
				});
				chipsLayout_->addWidget(chip);
			}
			item->setData(SlideRole, i);
			slideList_->addItem(item);
		}
		if (!slides_.isEmpty())
			slideList_->setCurrentRow(0);
	}
	chipsLayout_->addStretch(1);
	markLive();
	updatePreview();
}

CardContent WorshipTab::contentFor(int i) const
{
	CardContent c;
	if (song_ < 0 || song_ >= songs_.size() || i < 0 || i >= slides_.size())
		return c;
	const Song &s = songs_[song_];
	c.label = s.title + QString::fromUtf8(" · ") + s.sections[slides_[i].section].name;
	c.text = slides_[i].text;
	return c;
}

void WorshipTab::updatePreview()
{
	preview_->setContent(contentFor(slideList_->currentRow()), false);
}

void WorshipTab::updateOnAir()
{
	onAir_->setContent(blanked_ ? CardContent() : liveContent_, true);
	LiveState::instance().set(Channel::Lyrics, blanked_ ? CardContent() : liveContent_);
	blankBtn_->setText(blanked_ ? obs_module_text("Unblank") : obs_module_text("Blank"));
	showBtn_->setText((liveContent_.isEmpty() || blanked_) ? obs_module_text("OnScreen")
							       : QString::fromUtf8("● ") + obs_module_text("OnScreen"));
	markLive();
}

void WorshipTab::markLive()
{
	const bool sameSong = song_ >= 0 && song_ < songs_.size() && songs_[song_].path == liveSongPath_;
	for (int i = 0; i < slideList_->count(); i++)
		slideList_->item(i)->setData(CardItemDelegate::LiveRole,
					     sameSong && i == liveSlide_ && !liveContent_.isEmpty());
}

void WorshipTab::refreshPreviews()
{
	preview_->refresh();
	onAir_->refresh();
}

void WorshipTab::showSelected()
{
	const int row = slideList_->currentRow();
	if (row < 0)
		return;
	liveSongPath_ = songs_[song_].path;
	liveSlide_ = row;
	liveContent_ = contentFor(row);
	blanked_ = false;
	updateOnAir();
}

void WorshipTab::next()
{
	const int row = slideList_->currentRow();
	if (row + 1 < slideList_->count())
		slideList_->setCurrentRow(row + 1);
	if (oneKey)
		showSelected();
}

void WorshipTab::prev()
{
	const int row = slideList_->currentRow();
	if (row > 0)
		slideList_->setCurrentRow(row - 1);
	if (oneKey)
		showSelected();
}

void WorshipTab::clear()
{
	liveContent_ = CardContent();
	liveSlide_ = -1;
	liveSongPath_.clear();
	blanked_ = false;
	updateOnAir();
}

void WorshipTab::blank()
{
	if (liveContent_.isEmpty())
		return;
	blanked_ = !blanked_;
	updateOnAir();
}

void WorshipTab::editSong(int index)
{
	SongDialog dlg(this);
	const bool editing = index >= 0 && index < songs_.size();
	if (editing) {
		const Song &s = songs_[index];
		dlg.title->setText(s.title);
		dlg.author->setText(s.author);
		QString body;
		for (const Section &sec : s.sections)
			body += "[" + sec.name + "]\n" + sec.lines.join('\n') + "\n\n";
		dlg.lyrics->setPlainText(body.trimmed());
	}
	if (dlg.exec() != QDialog::Accepted)
		return;
	const QString title = dlg.title->text().trimmed().isEmpty() ? "Untitled" : dlg.title->text().trimmed();
	Song s = parseSong(dlg.lyrics->toPlainText(), title);
	s.title = title;
	s.author = dlg.author->text().trimmed();
	QDir().mkpath(dir_);
	QString path = editing ? songs_[index].path : QDir(dir_).filePath(songFileName(title));
	if (!editing && QFile::exists(path))
		path = QDir(dir_).filePath(
			songFileName(title + " " + QString::number(QDateTime::currentSecsSinceEpoch())));
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		QMessageBox::warning(this, obs_module_text("SongEditor"), "Could not save " + path);
		return;
	}
	f.write(s.toText().toUtf8());
	f.close();
	reloadLibrary(path);
}

void WorshipTab::importSongs()
{
	const QStringList files = QFileDialog::getOpenFileNames(this, obs_module_text("ImportSongs"), QString(),
								"Song text files (*.txt)");
	QDir().mkpath(dir_);
	QString last;
	for (const QString &src : files) {
		QString dst = QDir(dir_).filePath(QFileInfo(src).fileName());
		if (QFile::exists(dst))
			QFile::remove(dst);
		if (QFile::copy(src, dst))
			last = dst;
	}
	if (!files.isEmpty())
		reloadLibrary(last);
}

void WorshipTab::deleteSong()
{
	if (song_ < 0 || song_ >= songs_.size())
		return;
	const Song &s = songs_[song_];
	if (QMessageBox::question(this, obs_module_text("DeleteSong"),
				  QString(obs_module_text("DeleteSongConfirm")).arg(s.title)) != QMessageBox::Yes)
		return;
	QFile::remove(s.path);
	song_ = -1;
	reloadLibrary();
}

bool WorshipTab::eventFilter(QObject *obj, QEvent *ev)
{
	if (ev->type() != QEvent::KeyPress)
		return QWidget::eventFilter(obj, ev);
	auto *ke = static_cast<QKeyEvent *>(ev);
	const bool inSearch = obj == search_;
	switch (ke->key()) {
	case Qt::Key_Return:
	case Qt::Key_Enter:
		showSelected();
		return true;
	case Qt::Key_Escape:
		clear();
		return true;
	case Qt::Key_Down:
		if (inSearch) {
			next();
			return true;
		}
		break;
	case Qt::Key_Up:
		if (inSearch) {
			prev();
			return true;
		}
		break;
	case Qt::Key_Space:
	case Qt::Key_Right:
		if (!inSearch) {
			next();
			return true;
		}
		break;
	case Qt::Key_Backspace:
	case Qt::Key_Left:
		if (!inSearch) {
			prev();
			return true;
		}
		break;
	case Qt::Key_B:
		if (!inSearch) {
			blank();
			return true;
		}
		break;
	default:
		break;
	}
	return QWidget::eventFilter(obj, ev);
}

// ---------------------------------------------------------------------------
// WordTab

WordTab::WordTab(Dock *dock, const QString &biblesDir) : QWidget(dock), dock_(dock), dir_(biblesDir)
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(2, 6, 2, 2);
	v->setSpacing(6);

	auto *top = new QHBoxLayout;
	search_ = new QLineEdit;
	search_->setPlaceholderText(obs_module_text("SearchWord"));
	search_->setClearButtonEnabled(true);
	gear_ = new QToolButton;
	gear_->setText(QString::fromUtf8("⚙"));
	gear_->setPopupMode(QToolButton::InstantPopup);
	top->addWidget(search_, 1);
	top->addWidget(gear_);
	v->addLayout(top);

	auto *versions = new QHBoxLayout;
	primary_ = new QComboBox;
	secondary_ = new QComboBox;
	primary_->setToolTip(obs_module_text("PrimaryTranslation"));
	secondary_->setToolTip(obs_module_text("SecondTranslation"));
	primary_->setFocusPolicy(Qt::NoFocus);
	secondary_->setFocusPolicy(Qt::NoFocus);
	versions->addWidget(primary_, 3);
	versions->addWidget(secondary_, 2);
	v->addLayout(versions);

	listLabel_ = sectionLabel("VERSES");
	v->addWidget(listLabel_);
	verses_ = makeCardList();
	verses_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	v->addWidget(verses_, 3);

	preview_ = new CardPreview(Channel::Scripture, "PREVIEW");
	onAir_ = new CardPreview(Channel::Scripture, "ON AIR");
	v->addWidget(preview_, 1);
	v->addWidget(onAir_, 1);

	QPushButton *prevBtn, *clearBtn, *nextBtn;
	v->addWidget(controlBar(&prevBtn, &showBtn_, nullptr, &clearBtn, &nextBtn));
	v->addWidget(hintLabel(obs_module_text("Hint.Word")));

	auto *menu = new QMenu(gear_);
	menu->addAction(obs_module_text("ImportBible"), this, [this] { importBible(); });
	menu->addAction(obs_module_text("OpenBiblesFolder"), this,
			[this] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir_)); });
	menu->addAction(obs_module_text("ReloadBibles"), this, [this] {
		loaded_.clear();
		reloadBibles();
	});
	menu->addSeparator();
	QAction *one = menu->addAction(obs_module_text("OneKey"));
	one->setCheckable(true);
	connect(menu, &QMenu::aboutToShow, this, [this, one] { one->setChecked(oneKey); });
	connect(one, &QAction::toggled, this, [this](bool on) {
		oneKey = on;
		dock_->saveSettings();
	});
	menu->addAction(obs_module_text("AddScriptureSource"), this, [] {
		addSourceToCurrentScene(WW_SCRIPTURE_SOURCE_ID, obs_module_text("ScriptureLowerThird"));
	});
	gear_->setMenu(menu);

	debounce_ = new QTimer(this);
	debounce_->setSingleShot(true);
	debounce_->setInterval(200);
	connect(debounce_, &QTimer::timeout, this, [this] { resolve(); });
	connect(search_, &QLineEdit::textChanged, this, [this] { debounce_->start(); });
	connect(primary_, &QComboBox::currentIndexChanged, this, [this] {
		resolve();
		dock_->saveSettings();
	});
	connect(secondary_, &QComboBox::currentIndexChanged, this, [this] {
		updatePreview();
		dock_->saveSettings();
	});
	connect(verses_, &QListWidget::itemSelectionChanged, this, [this] { updatePreview(); });
	connect(verses_, &QListWidget::itemDoubleClicked, this, [this] { showSelected(); });
	connect(prevBtn, &QPushButton::clicked, this, [this] { prev(); });
	connect(nextBtn, &QPushButton::clicked, this, [this] { next(); });
	connect(showBtn_, &QPushButton::clicked, this, [this] { showSelected(); });
	connect(clearBtn, &QPushButton::clicked, this, [this] { clear(); });

	search_->installEventFilter(this);
	verses_->installEventFilter(this);
	installEventFilter(this);

	reloadBibles();
}

void WordTab::reloadBibles()
{
	const QString keepP = primaryId(), keepS = secondaryId();
	files_.clear();
	QDir d(dir_);
	for (const QFileInfo &fi : d.entryInfoList({"*.tsv", "*.json", "*.xml"}, QDir::Files, QDir::Name))
		files_.insert(fi.completeBaseName(), fi.absoluteFilePath());

	QSignalBlocker b1(primary_), b2(secondary_);
	primary_->clear();
	secondary_->clear();
	secondary_->addItem(obs_module_text("None"), QString());
	for (auto it = files_.begin(); it != files_.end(); ++it) {
		static const QMap<QString, QString> known = {
			{"KJV", "King James Version (KJV)"},     {"ASV", "American Standard Version (ASV)"},
			{"WEB", "World English Bible (WEB)"},    {"YLT", "Young's Literal Translation (YLT)"},
			{"BBE", "Bible in Basic English (BBE)"},
		};
		const QString label = known.value(it.key().toUpper(), it.key());
		primary_->addItem(label, it.key());
		secondary_->addItem(label, it.key());
	}
	b1.unblock();
	b2.unblock();
	setVersions(keepP.isEmpty() && files_.contains("KJV") ? QString("KJV") : keepP, keepS);
	resolve();
}

void WordTab::setVersions(const QString &primary, const QString &secondary)
{
	QSignalBlocker b1(primary_), b2(secondary_);
	int i = primary_->findData(primary);
	if (i >= 0)
		primary_->setCurrentIndex(i);
	i = secondary_->findData(secondary);
	secondary_->setCurrentIndex(i >= 0 ? i : 0);
}

QString WordTab::primaryId() const
{
	return primary_->currentData().toString();
}

QString WordTab::secondaryId() const
{
	return secondary_->currentData().toString();
}

Bible *WordTab::bible(const QString &id)
{
	if (id.isEmpty() || !files_.contains(id))
		return nullptr;
	auto it = loaded_.find(id);
	if (it != loaded_.end())
		return it.value().get();
	QString err;
	std::unique_ptr<Bible> b = Bible::load(files_.value(id), &err);
	if (!b) {
		blog(LOG_WARNING, "[worship-word] %s", err.toUtf8().constData());
		loaded_.insert(id, nullptr);
		return nullptr;
	}
	auto shared = std::shared_ptr<Bible>(std::move(b));
	loaded_.insert(id, shared);
	return shared.get();
}

void WordTab::resolve()
{
	Bible *b = bible(primaryId());
	const QString q = search_->text().trimmed();
	if (!b) {
		verses_->clear();
		listLabel_->setText(files_.isEmpty() ? obs_module_text("NoBibles") : "VERSES");
		updatePreview();
		return;
	}
	if (q.isEmpty())
		return;
	Ref r = parseReference(q, &b->books);
	if (r.valid() && b->verseCount(r.book, r.chapter) > 0) {
		loadChapter(r.book, r.chapter, r.verseFrom, r.verseTo);
		return;
	}
	if (q.size() >= 3) {
		showResults(b->search(q, 200));
		return;
	}
}

void WordTab::loadChapter(int book, int chapter, int from, int to)
{
	Bible *b = bible(primaryId());
	if (!b)
		return;
	QSignalBlocker block(verses_);
	verses_->clear();
	const int n = b->verseCount(book, chapter);
	listLabel_->setText(QString("%1 %2 · VERSES").arg(b->bookName(book).toUpper()).arg(chapter));
	for (int v = 1; v <= n; v++) {
		auto *item = new QListWidgetItem(b->verse(book, chapter, v));
		item->setData(CardItemDelegate::LabelRole, QString("Verse %1").arg(v));
		item->setData(BookRole, book);
		item->setData(ChapterRole, chapter);
		item->setData(VerseRole, v);
		verses_->addItem(item);
	}
	from = std::clamp(from > 0 ? from : 1, 1, std::max(1, n));
	to = std::clamp(to > 0 ? to : from, from, std::max(1, n));
	for (int v = from; v <= to && v <= n; v++)
		verses_->item(v - 1)->setSelected(true);
	if (n > 0) {
		verses_->setCurrentItem(verses_->item(from - 1), QItemSelectionModel::NoUpdate);
		verses_->scrollToItem(verses_->item(from - 1), QAbstractItemView::PositionAtCenter);
	}
	block.unblock();
	markLive();
	updatePreview();
}

void WordTab::showResults(const QVector<Hit> &hits)
{
	Bible *b = bible(primaryId());
	if (!b)
		return;
	QSignalBlocker block(verses_);
	verses_->clear();
	listLabel_->setText(QString("SEARCH · %1 %2").arg(hits.size()).arg(hits.size() == 1 ? "RESULT" : "RESULTS"));
	for (const Hit &h : hits) {
		auto *item = new QListWidgetItem(b->verse(h.book, h.chapter, h.verse));
		item->setData(CardItemDelegate::LabelRole, formatRef(b->bookName(h.book), h.chapter, h.verse, h.verse));
		item->setData(BookRole, h.book);
		item->setData(ChapterRole, h.chapter);
		item->setData(VerseRole, h.verse);
		verses_->addItem(item);
	}
	if (verses_->count() > 0) {
		verses_->item(0)->setSelected(true);
		verses_->setCurrentRow(0, QItemSelectionModel::NoUpdate);
	}
	block.unblock();
	markLive();
	updatePreview();
}

CardContent WordTab::contentForSelection(QString *key) const
{
	CardContent c;
	auto *self = const_cast<WordTab *>(this);
	Bible *b = self->bible(primaryId());
	if (!b)
		return c;
	QList<QListWidgetItem *> items = verses_->selectedItems();
	if (items.isEmpty())
		return c;
	std::sort(items.begin(), items.end(),
		  [this](QListWidgetItem *a, QListWidgetItem *b2) { return verses_->row(a) < verses_->row(b2); });
	// Use the first item's chapter; keep only items from that chapter
	const int book = items[0]->data(BookRole).toInt();
	const int chapter = items[0]->data(ChapterRole).toInt();
	QVector<int> vs;
	for (QListWidgetItem *it : items)
		if (it->data(BookRole).toInt() == book && it->data(ChapterRole).toInt() == chapter)
			vs.push_back(it->data(VerseRole).toInt());
	std::sort(vs.begin(), vs.end());
	vs.erase(std::unique(vs.begin(), vs.end()), vs.end());

	auto textFrom = [&](Bible *bb) {
		QStringList parts;
		for (int v : vs) {
			const QString t = bb->verse(book, chapter, v);
			if (!t.isEmpty())
				parts << (vs.size() > 1 ? QString("%1 %2").arg(v).arg(t) : t);
		}
		return parts.join(' ');
	};
	const bool contiguous = vs.size() == 1 || vs.last() - vs.first() + 1 == vs.size();
	QString label = contiguous ? formatRef(b->bookName(book), chapter, vs.first(), vs.last())
				   : QString("%1 %2:%3").arg(b->bookName(book)).arg(chapter).arg([&] {
					     QStringList l;
					     for (int v : vs)
						     l << QString::number(v);
					     return l.join(',');
				     }());
	c.text = textFrom(b);
	Bible *second = self->bible(secondaryId());
	if (second && second != b) {
		c.text2 = textFrom(second);
		c.badge = b->id;
		c.badge2 = second->id;
		c.label = label;
	} else {
		c.label = label + QString::fromUtf8(" · ") + b->id;
	}
	if (key)
		*key = QString("%1|%2|%3").arg(book).arg(chapter).arg([&] {
			QStringList l;
			for (int v : vs)
				l << QString::number(v);
			return l.join(',');
		}());
	return c;
}

void WordTab::updatePreview()
{
	preview_->setContent(contentForSelection(nullptr), false);
}

void WordTab::markLive()
{
	// mark items whose verse is in the live selection
	const QStringList parts = liveKey_.split('|');
	QSet<int> liveVerses;
	int book = 0, chapter = 0;
	if (parts.size() == 3) {
		book = parts[0].toInt();
		chapter = parts[1].toInt();
		for (const QString &v : parts[2].split(','))
			liveVerses.insert(v.toInt());
	}
	for (int i = 0; i < verses_->count(); i++) {
		QListWidgetItem *it = verses_->item(i);
		const bool live = !liveContent_.isEmpty() && it->data(BookRole).toInt() == book &&
				  it->data(ChapterRole).toInt() == chapter &&
				  liveVerses.contains(it->data(VerseRole).toInt());
		it->setData(CardItemDelegate::LiveRole, live);
	}
}

void WordTab::refreshPreviews()
{
	preview_->refresh();
	onAir_->refresh();
}

void WordTab::showSelected()
{
	QString key;
	CardContent c = contentForSelection(&key);
	if (c.isEmpty())
		return;
	liveContent_ = c;
	liveKey_ = key;
	LiveState::instance().set(Channel::Scripture, c);
	onAir_->setContent(c, true);
	showBtn_->setText(QString::fromUtf8("● ") + obs_module_text("OnScreen"));
	markLive();
}

void WordTab::clear()
{
	liveContent_ = CardContent();
	liveKey_.clear();
	LiveState::instance().set(Channel::Scripture, CardContent());
	onAir_->setContent(CardContent(), true);
	showBtn_->setText(obs_module_text("OnScreen"));
	markLive();
}

void WordTab::move(int delta)
{
	int row = verses_->currentRow();
	const QList<QListWidgetItem *> sel = verses_->selectedItems();
	if (!sel.isEmpty()) {
		int lo = INT_MAX, hi = -1;
		for (QListWidgetItem *it : sel) {
			lo = std::min(lo, verses_->row(it));
			hi = std::max(hi, verses_->row(it));
		}
		row = delta > 0 ? hi : lo;
	}
	const int target = std::clamp(row + delta, 0, verses_->count() - 1);
	if (verses_->count() == 0)
		return;
	verses_->clearSelection();
	verses_->setCurrentRow(target);
	verses_->item(target)->setSelected(true);
	verses_->scrollToItem(verses_->item(target));
	if (oneKey)
		showSelected();
}

void WordTab::next()
{
	move(+1);
}

void WordTab::prev()
{
	move(-1);
}

void WordTab::importBible()
{
	const QStringList files = QFileDialog::getOpenFileNames(this, obs_module_text("ImportBible"), QString(),
								"Bibles (*.xml *.json *.tsv)");
	if (files.isEmpty())
		return;
	QDir().mkpath(dir_);
	QStringList failed;
	QString lastId;
	for (const QString &src : files) {
		QString err;
		if (!Bible::load(src, &err)) {
			failed << QFileInfo(src).fileName() + ": " + err;
			continue;
		}
		const QString dst = QDir(dir_).filePath(QFileInfo(src).fileName());
		if (QFile::exists(dst))
			QFile::remove(dst);
		QFile::copy(src, dst);
		lastId = QFileInfo(dst).completeBaseName();
		loaded_.remove(lastId);
	}
	reloadBibles();
	if (!failed.isEmpty())
		QMessageBox::warning(this, obs_module_text("ImportBible"), failed.join('\n'));
	if (!lastId.isEmpty()) {
		setVersions(lastId, secondaryId() == lastId ? QString() : secondaryId());
		resolve();
		dock_->saveSettings();
	}
}

bool WordTab::eventFilter(QObject *obj, QEvent *ev)
{
	if (ev->type() != QEvent::KeyPress)
		return QWidget::eventFilter(obj, ev);
	auto *ke = static_cast<QKeyEvent *>(ev);
	const bool inSearch = obj == search_;
	switch (ke->key()) {
	case Qt::Key_Return:
	case Qt::Key_Enter:
		if (inSearch && debounce_->isActive()) {
			debounce_->stop();
			resolve();
		}
		showSelected();
		return true;
	case Qt::Key_Escape:
		clear();
		return true;
	case Qt::Key_Down:
		if (inSearch) {
			next();
			return true;
		}
		break;
	case Qt::Key_Up:
		if (inSearch) {
			prev();
			return true;
		}
		break;
	case Qt::Key_Space:
	case Qt::Key_Right:
		if (!inSearch) {
			next();
			return true;
		}
		break;
	case Qt::Key_Backspace:
	case Qt::Key_Left:
		if (!inSearch) {
			prev();
			return true;
		}
		break;
	default:
		break;
	}
	return QWidget::eventFilter(obj, ev);
}

} // namespace ww
