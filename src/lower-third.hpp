/*
Worship & Word for OBS
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#define WW_LYRICS_SOURCE_ID "ww_lyrics_lower_third"
#define WW_SCRIPTURE_SOURCE_ID "ww_scripture_lower_third"

#include "card.hpp"

struct obs_data;
typedef struct obs_data obs_data_t;

void ww_register_lower_thirds();

// Card style from a Lower Third source's settings (used by the dock previews).
ww::CardStyle ww_style_from_settings(obs_data_t *settings);
