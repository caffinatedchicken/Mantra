// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include "share_stream.h"
#include "shield_web.h"

// Hold the ordinary-network lease for the complete filesystem operation.
struct LocalStorageAccess {
    HANDLE lease=nullptr;
    GUID adapter{};
    LONG status=shield_request_mode(&adapter,&lease);
    LocalStorageAccess()=default;
    LocalStorageAccess(const LocalStorageAccess &)=delete;
    LocalStorageAccess &operator=(const LocalStorageAccess &)=delete;
    ~LocalStorageAccess(){if(lease)CloseHandle(lease);}
    bool allows(const std::filesystem::path &path) const {
        return status==ERROR_SUCCESS && !path.empty() && (lease || shield_plain_local(path.c_str()));
    }
};
