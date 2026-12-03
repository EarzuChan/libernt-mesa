/*
 * PROJECT:     LiberNT Direct3D 12 software user-mode driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     LLVMpipe screen bootstrap for softgpud3d12.dll
 * COPYRIGHT:   Copyright 2026 Earzu Chan <contact@earzuchan.me>
 */

#include <windows.h>

#include "util/u_memory.h"
#include "frontend/sw_winsys.h"
#include "pipe/p_screen.h"
#include "llvmpipe/lp_public.h"

static bool
sgd12_sw_is_format_supported(struct sw_winsys *ws, unsigned tex_usage, enum pipe_format format)
{
   (void)ws;
   (void)tex_usage;
   (void)format;
   return false;
}

static void
sgd12_sw_destroy(struct sw_winsys *ws)
{
   FREE(ws);
}

struct pipe_screen *sgd12_create_screen(void);

struct pipe_screen *
sgd12_create_screen(void)
{
   struct sw_winsys *winsys = CALLOC_STRUCT(sw_winsys);
   if (!winsys)
      return NULL;

   winsys->destroy = sgd12_sw_destroy;
   winsys->is_displaytarget_format_supported = sgd12_sw_is_format_supported;

   struct pipe_screen *screen = llvmpipe_create_screen(winsys);
   if (!screen) {
      FREE(winsys);
      return NULL;
   }
   return screen;
}
