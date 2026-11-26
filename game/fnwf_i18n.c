/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — translations.
 */
#include "fnwf_i18n.h"

static const char *const g_table[LANG_COUNT][S_COUNT] = {
    {
#define FNWF_STR_PT(id, pt, en) pt,
        FNWF_STRINGS(FNWF_STR_PT)
#undef FNWF_STR_PT
    },
    {
#define FNWF_STR_EN(id, pt, en) en,
        FNWF_STRINGS(FNWF_STR_EN)
#undef FNWF_STR_EN
    },
};

static fnwf_lang g_lang = LANG_PT;

void fnwf_set_lang(fnwf_lang lang) { g_lang = (lang >= 0 && lang < LANG_COUNT) ? lang : LANG_PT; }
fnwf_lang fnwf_get_lang(void) { return g_lang; }

const char *T(fnwf_str id)
{
    if ((int)id < 0 || id >= S_COUNT) return "?";
    return g_table[g_lang][id];
}
