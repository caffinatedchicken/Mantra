// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wchar.h>
static int mp3_path(const wchar_t *path){
    const wchar_t *ext=wcsrchr(path,L'.');
    return ext && !_wcsicmp(ext,L".mp3");
}
