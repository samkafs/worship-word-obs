/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

// The "Lyrics Lower Third" and "Scripture Lower Third" sources. They draw
// whatever the Worship & Word dock has put on screen, as a styled card.

#include "lower-third.hpp"
#include "card.hpp"

#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>

#include <algorithm>
#include <atomic>
#include <mutex>

using namespace ww;

namespace {

struct Layer {
	gs_texture_t *tex = nullptr;
	QPoint pos;
	QSize size;
	float alpha = 0.0f;
};

struct LowerThird {
	obs_source_t *source = nullptr;
	Channel channel = Channel::Lyrics;
	gs_effect_t *effect = nullptr;

	std::mutex mutex; // guards style/sample/fadeMs
	CardStyle style;
	bool sample = false;
	int fadeMs = 300;
	std::atomic<bool> styleDirty{true};

	// tick-thread state
	uint64_t seenVersion = 0;
	uint32_t canvasW = 0, canvasH = 0;

	// handed from tick to render
	std::mutex pendingMutex;
	bool hasPending = false;
	bool pendingFade = false;
	RenderedCard pending;

	Layer cur, old;
};

CardContent sampleContent(Channel ch)
{
	if (ch == Channel::Lyrics)
		return {"Song title · Verse 1", "Sample lyric line for positioning", "", "", ""};
	return {"John 3:16", "For God so loved the world, that he gave his only begotten Son.", "KJV", "", ""};
}

QColor fromObsColor(long long c)
{
	// OBS stores colors as 0xAABBGGRR
	return QColor(int(c & 0xff), int((c >> 8) & 0xff), int((c >> 16) & 0xff));
}

} // namespace

CardStyle ww_style_from_settings(obs_data_t *s)
{
	CardStyle st;
	st.background = (int)obs_data_get_int(s, "bg_style");
	st.customColor = fromObsColor(obs_data_get_int(s, "custom_color"));
	st.opacity = (int)obs_data_get_int(s, "card_opacity");
	st.imagePath = QString::fromUtf8(obs_data_get_string(s, "bg_image"));
	st.scaling = (int)obs_data_get_int(s, "image_scaling");
	st.shadow = obs_data_get_bool(s, "drop_shadow");
	st.shadowIntensity = (int)obs_data_get_int(s, "shadow_intensity");

	obs_data_t *font = obs_data_get_obj(s, "font");
	if (font) {
		const char *face = obs_data_get_string(font, "face");
		if (face && *face)
			st.font = QFont(QString::fromUtf8(face));
		const int flags = (int)obs_data_get_int(font, "flags");
		st.font.setBold(flags & OBS_FONT_BOLD);
		st.font.setItalic(flags & OBS_FONT_ITALIC);
		st.font.setUnderline(flags & OBS_FONT_UNDERLINE);
		const int size = (int)obs_data_get_int(font, "size");
		if (size > 0)
			st.fontSize = size;
		obs_data_release(font);
	}
	st.autoTextColor = obs_data_get_bool(s, "auto_text_color");
	st.textColor = fromObsColor(obs_data_get_int(s, "text_color"));
	st.align = (int)obs_data_get_int(s, "alignment");
	st.liveDot = obs_data_get_bool(s, "live_dot");
	st.referenceBar = obs_data_get_bool(s, "reference_bar");
	st.position = (int)obs_data_get_int(s, "screen_position");
	st.widthPercent = (int)obs_data_get_int(s, "card_width");
	st.margin = (int)obs_data_get_int(s, "edge_margin");
	st.radius = (int)obs_data_get_int(s, "corner_radius");
	st.maxHeightPercent = (int)obs_data_get_int(s, "max_height");
	st.twoLayout = (int)obs_data_get_int(s, "two_layout");
	st.badges = obs_data_get_bool(s, "translation_badges");
	return st;
}

namespace {

void readSettings(LowerThird *lt, obs_data_t *s)
{
	CardStyle st = ww_style_from_settings(s);
	std::lock_guard<std::mutex> lock(lt->mutex);
	lt->style = st;
	lt->sample = obs_data_get_bool(s, "sample_card");
	lt->fadeMs = (int)obs_data_get_int(s, "fade_ms");
	lt->styleDirty = true;
}

void destroyLayer(Layer &l)
{
	if (l.tex)
		gs_texture_destroy(l.tex);
	l = Layer();
}

// ---------------------------------------------------------------------------

const char *lyricsName(void *)
{
	return obs_module_text("LyricsLowerThird");
}

const char *scriptureName(void *)
{
	return obs_module_text("ScriptureLowerThird");
}

void *create(obs_data_t *settings, obs_source_t *source, Channel ch)
{
	auto *lt = new LowerThird;
	lt->source = source;
	lt->channel = ch;
	char *path = obs_module_file("effects/ww-fade.effect");
	obs_enter_graphics();
	lt->effect = gs_effect_create_from_file(path, nullptr);
	obs_leave_graphics();
	bfree(path);
	readSettings(lt, settings);
	return lt;
}

void *createLyrics(obs_data_t *s, obs_source_t *src)
{
	return create(s, src, Channel::Lyrics);
}

void *createScripture(obs_data_t *s, obs_source_t *src)
{
	return create(s, src, Channel::Scripture);
}

void destroy(void *data)
{
	auto *lt = static_cast<LowerThird *>(data);
	obs_enter_graphics();
	destroyLayer(lt->cur);
	destroyLayer(lt->old);
	if (lt->effect)
		gs_effect_destroy(lt->effect);
	obs_leave_graphics();
	delete lt;
}

void update(void *data, obs_data_t *settings)
{
	readSettings(static_cast<LowerThird *>(data), settings);
}

uint32_t getWidth(void *data)
{
	auto *lt = static_cast<LowerThird *>(data);
	return lt->canvasW ? lt->canvasW : 1920;
}

uint32_t getHeight(void *data)
{
	auto *lt = static_cast<LowerThird *>(data);
	return lt->canvasH ? lt->canvasH : 1080;
}

void tick(void *data, float seconds)
{
	auto *lt = static_cast<LowerThird *>(data);

	obs_video_info ovi;
	if (obs_get_video_info(&ovi) && (ovi.base_width != lt->canvasW || ovi.base_height != lt->canvasH)) {
		lt->canvasW = ovi.base_width;
		lt->canvasH = ovi.base_height;
		lt->styleDirty = true;
	}

	uint64_t version = 0;
	CardContent content = LiveState::instance().get(lt->channel, &version);
	const bool contentChanged = version != lt->seenVersion;
	const bool styleChanged = lt->styleDirty.exchange(false);

	CardStyle style;
	bool sample;
	int fadeMs;
	{
		std::lock_guard<std::mutex> lock(lt->mutex);
		style = lt->style;
		sample = lt->sample;
		fadeMs = lt->fadeMs;
	}

	if (contentChanged || styleChanged) {
		lt->seenVersion = version;
		bool live = true;
		if (content.isEmpty() && sample) {
			content = sampleContent(lt->channel);
			live = false;
		}
		RenderedCard card = renderCard(style, content, QSize(lt->canvasW, lt->canvasH), live);
		std::lock_guard<std::mutex> lock(lt->pendingMutex);
		lt->pending = card;
		lt->hasPending = true;
		lt->pendingFade = contentChanged && fadeMs > 0;
	}

	// Advance fades
	const float step = fadeMs > 0 ? seconds * 1000.0f / float(fadeMs) : 1.0f;
	lt->cur.alpha = std::min(1.0f, lt->cur.alpha + step);
	lt->old.alpha = std::max(0.0f, lt->old.alpha - step);
}

void drawLayer(LowerThird *lt, const Layer &l)
{
	if (!l.tex || l.alpha <= 0.0f)
		return;
	gs_eparam_t *image = gs_effect_get_param_by_name(lt->effect, "image");
	gs_eparam_t *opacity = gs_effect_get_param_by_name(lt->effect, "opacity");
	gs_effect_set_texture_srgb(image, l.tex);
	gs_effect_set_float(opacity, l.alpha);
	gs_matrix_push();
	gs_matrix_translate3f((float)l.pos.x(), (float)l.pos.y(), 0.0f);
	while (gs_effect_loop(lt->effect, "Draw"))
		gs_draw_sprite(l.tex, 0, (uint32_t)l.size.width(), (uint32_t)l.size.height());
	gs_matrix_pop();
}

void render(void *data, gs_effect_t *)
{
	auto *lt = static_cast<LowerThird *>(data);
	if (!lt->effect)
		return;

	{
		std::lock_guard<std::mutex> lock(lt->pendingMutex);
		if (lt->hasPending) {
			lt->hasPending = false;
			Layer next;
			if (!lt->pending.isNull()) {
				const QImage &img = lt->pending.image;
				const uint8_t *bits = img.constBits();
				next.tex = gs_texture_create((uint32_t)img.width(), (uint32_t)img.height(), GS_BGRA, 1,
							     &bits, 0);
				next.pos = lt->pending.pos;
				next.size = img.size();
			}
			lt->pending = RenderedCard();
			if (lt->pendingFade) {
				destroyLayer(lt->old);
				lt->old = lt->cur;
				next.alpha = 0.0f;
			} else {
				destroyLayer(lt->cur);
				destroyLayer(lt->old);
				next.alpha = 1.0f;
			}
			lt->cur = next;
		}
	}

	const bool previous = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(true);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	drawLayer(lt, lt->old);
	drawLayer(lt, lt->cur);
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(previous);
}

// ---------------------------------------------------------------------------

bool bgStyleChanged(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
	const int style = (int)obs_data_get_int(s, "bg_style");
	obs_property_set_visible(obs_properties_get(props, "custom_color"), style == CardStyle::CustomColor);
	obs_property_set_visible(obs_properties_get(props, "bg_image"), style == CardStyle::Image);
	obs_property_set_visible(obs_properties_get(props, "image_scaling"), style == CardStyle::Image);
	obs_property_set_visible(obs_properties_get(props, "card_opacity"), style != CardStyle::Transparent);
	return true;
}

bool shadowChanged(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
	obs_property_set_visible(obs_properties_get(props, "shadow_intensity"), obs_data_get_bool(s, "drop_shadow"));
	return true;
}

bool textColorChanged(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
	obs_property_set_visible(obs_properties_get(props, "text_color"), !obs_data_get_bool(s, "auto_text_color"));
	return true;
}

obs_properties_t *properties(void *data)
{
	auto *lt = static_cast<LowerThird *>(data);
	const bool scripture = lt && lt->channel == Channel::Scripture;
	obs_properties_t *props = obs_properties_create();

	obs_property_t *p = obs_properties_add_list(props, "bg_style", obs_module_text("BackgroundStyle"),
						    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Bg.Light"), CardStyle::Light);
	obs_property_list_add_int(p, obs_module_text("Bg.Dark"), CardStyle::Dark);
	obs_property_list_add_int(p, obs_module_text("Bg.Custom"), CardStyle::CustomColor);
	obs_property_list_add_int(p, obs_module_text("Bg.Transparent"), CardStyle::Transparent);
	obs_property_list_add_int(p, obs_module_text("Bg.Image"), CardStyle::Image);
	obs_property_set_modified_callback(p, bgStyleChanged);

	obs_properties_add_color(props, "custom_color", obs_module_text("CardColor"));
	obs_properties_add_int_slider(props, "card_opacity", obs_module_text("CardOpacity"), 0, 100, 1);
	obs_properties_add_path(props, "bg_image", obs_module_text("BackgroundImage"), OBS_PATH_FILE,
				"Images (*.png *.jpg *.jpeg *.bmp *.webp)", nullptr);
	p = obs_properties_add_list(props, "image_scaling", obs_module_text("ImageScaling"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Scale.Cover"), CardStyle::Cover);
	obs_property_list_add_int(p, obs_module_text("Scale.Contain"), CardStyle::Contain);
	obs_property_list_add_int(p, obs_module_text("Scale.Stretch"), CardStyle::Stretch);

	p = obs_properties_add_bool(props, "drop_shadow", obs_module_text("DropShadow"));
	obs_property_set_modified_callback(p, shadowChanged);
	obs_properties_add_int_slider(props, "shadow_intensity", obs_module_text("ShadowIntensity"), 0, 100, 1);

	obs_properties_add_font(props, "font", obs_module_text("Font"));
	p = obs_properties_add_bool(props, "auto_text_color", obs_module_text("AutoTextColor"));
	obs_property_set_modified_callback(p, textColorChanged);
	obs_properties_add_color(props, "text_color", obs_module_text("TextColor"));

	p = obs_properties_add_list(props, "alignment", obs_module_text("Alignment"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Align.Left"), CardStyle::Left);
	obs_property_list_add_int(p, obs_module_text("Align.Center"), CardStyle::Center);
	obs_property_list_add_int(p, obs_module_text("Align.Right"), CardStyle::Right);

	obs_properties_add_bool(props, "live_dot", obs_module_text("LiveDot"));
	obs_properties_add_bool(props, "reference_bar", obs_module_text(scripture ? "ReferenceBar" : "TitleBar"));

	p = obs_properties_add_list(props, "screen_position", obs_module_text("ScreenPosition"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Pos.BottomCenter"), CardStyle::BottomCenter);
	obs_property_list_add_int(p, obs_module_text("Pos.BottomLeft"), CardStyle::BottomLeft);
	obs_property_list_add_int(p, obs_module_text("Pos.BottomRight"), CardStyle::BottomRight);
	obs_property_list_add_int(p, obs_module_text("Pos.Middle"), CardStyle::Middle);
	obs_property_list_add_int(p, obs_module_text("Pos.Top"), CardStyle::TopCenter);
	obs_property_list_add_int(p, obs_module_text("Pos.Full"), CardStyle::FullScreen);

	obs_properties_add_int_slider(props, "card_width", obs_module_text("CardWidth"), 20, 100, 1);
	obs_properties_add_int_slider(props, "max_height", obs_module_text("MaxHeight"), 15, 90, 1);
	obs_properties_add_int(props, "edge_margin", obs_module_text("EdgeMargin"), 0, 400, 2);
	obs_properties_add_int(props, "corner_radius", obs_module_text("CornerRadius"), 0, 80, 1);
	obs_properties_add_int(props, "fade_ms", obs_module_text("FadeMs"), 0, 3000, 50);
	obs_properties_add_bool(props, "sample_card", obs_module_text("SampleCard"));

	if (scripture) {
		p = obs_properties_add_list(props, "two_layout", obs_module_text("TwoLayout"), OBS_COMBO_TYPE_LIST,
					    OBS_COMBO_FORMAT_INT);
		obs_property_list_add_int(p, obs_module_text("Two.Side"), CardStyle::SideBySide);
		obs_property_list_add_int(p, obs_module_text("Two.Stacked"), CardStyle::Stacked);
		obs_properties_add_bool(props, "translation_badges", obs_module_text("TranslationBadges"));
	}
	return props;
}

void defaults(obs_data_t *s, Channel ch)
{
	obs_data_set_default_int(s, "bg_style", CardStyle::Light);
	obs_data_set_default_int(s, "custom_color", 0xFF603018); // ABGR: dark blue
	obs_data_set_default_int(s, "card_opacity", 100);
	obs_data_set_default_int(s, "image_scaling", CardStyle::Cover);
	obs_data_set_default_bool(s, "drop_shadow", true);
	obs_data_set_default_int(s, "shadow_intensity", 40);

	obs_data_t *font = obs_data_create();
#ifdef _WIN32
	obs_data_set_default_string(font, "face", "Segoe UI");
#elif defined(__APPLE__)
	obs_data_set_default_string(font, "face", "Helvetica Neue");
#else
	obs_data_set_default_string(font, "face", "Sans Serif");
#endif
	obs_data_set_default_int(font, "size", ch == Channel::Lyrics ? 48 : 40);
	obs_data_set_default_int(font, "flags", ch == Channel::Lyrics ? OBS_FONT_BOLD : 0);
	obs_data_set_default_obj(s, "font", font);
	obs_data_release(font);

	obs_data_set_default_bool(s, "auto_text_color", true);
	obs_data_set_default_int(s, "text_color", 0xFFFFFFFF);
	obs_data_set_default_int(s, "alignment", ch == Channel::Lyrics ? CardStyle::Center : CardStyle::Left);
	obs_data_set_default_bool(s, "live_dot", true);
	obs_data_set_default_bool(s, "reference_bar", true);
	obs_data_set_default_int(s, "screen_position",
				 ch == Channel::Lyrics ? CardStyle::BottomCenter : CardStyle::BottomLeft);
	obs_data_set_default_int(s, "card_width", ch == Channel::Lyrics ? 62 : 48);
	obs_data_set_default_int(s, "max_height", 45);
	obs_data_set_default_int(s, "edge_margin", 64);
	obs_data_set_default_int(s, "corner_radius", 14);
	obs_data_set_default_int(s, "fade_ms", 300);
	obs_data_set_default_bool(s, "sample_card", false);
	obs_data_set_default_int(s, "two_layout", CardStyle::SideBySide);
	obs_data_set_default_bool(s, "translation_badges", true);
}

void lyricsDefaults(obs_data_t *s)
{
	defaults(s, Channel::Lyrics);
}

void scriptureDefaults(obs_data_t *s)
{
	defaults(s, Channel::Scripture);
}

obs_source_info makeInfo(const char *id, Channel ch)
{
	obs_source_info info = {};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.get_name = ch == Channel::Lyrics ? lyricsName : scriptureName;
	info.create = ch == Channel::Lyrics ? createLyrics : createScripture;
	info.destroy = destroy;
	info.update = update;
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_tick = tick;
	info.video_render = render;
	info.get_properties = properties;
	info.get_defaults = ch == Channel::Lyrics ? lyricsDefaults : scriptureDefaults;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	return info;
}

} // namespace

void ww_register_lower_thirds()
{
	static obs_source_info lyrics = makeInfo(WW_LYRICS_SOURCE_ID, Channel::Lyrics);
	static obs_source_info scripture = makeInfo(WW_SCRIPTURE_SOURCE_ID, Channel::Scripture);
	obs_register_source(&lyrics);
	obs_register_source(&scripture);
}
