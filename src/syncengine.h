#pragma once

#include <functional>

#include "types.h"

class SyncEngine
{
public:
    using ProgressFn = std::function<void(const QString &message, int percent)>;

    static SyncResult run(const SyncConfig &config, bool forceFull, const ProgressFn &progress = {});
};
