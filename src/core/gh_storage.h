#ifndef GH_STORAGE_H
#define GH_STORAGE_H

#include "core/gh_types.h"

#include <stdbool.h>

/* Zero-dependency JSON persistence for GhSettings and GhStats (UTF-8 path) */
bool gh_storage_load(const char *path, GhSettings *settings, GhStats *stats);
bool gh_storage_save(const char *path, const GhSettings *settings, const GhStats *stats);

#endif /* GH_STORAGE_H */
