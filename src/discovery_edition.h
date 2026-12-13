/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "discovery.h"
#include <string>
struct DiscoveryEdition {
    std::string artist,album,edition;
    int library=D_LOCAL,medium=D_UNKNOWN,year=0;
    bool complete=false;
    ListeningStats history{};
};
