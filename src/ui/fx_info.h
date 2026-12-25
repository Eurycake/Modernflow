#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "core/types.h"
/* Reads playtime and description for the focused game off the draw thread. */
bool fx_info_ready(const GameEntry *g, char *pt, size_t max);
