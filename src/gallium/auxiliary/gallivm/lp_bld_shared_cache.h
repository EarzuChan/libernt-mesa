/*
 * PROJECT:     LiberNT Mesa Gallivm Shared Shader Cache
 * LICENSE:     MIT
 * PURPOSE:     Cross-process read-only NT Section shader cache with zero-LLVM hit path
 */

#ifndef LP_BLD_SHARED_CACHE_H
#define LP_BLD_SHARED_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LP_SHARED_CACHE_MAX_ENTRIES 4

#define LP_SHCACHE_STAGE_FS    0x46533031u
#define LP_SHCACHE_STAGE_CS    0x43533031u
#define LP_SHCACHE_STAGE_SETUP 0x53543031u
#define LP_SHCACHE_STAGE_VS    0x56533031u
#define LP_SHCACHE_STAGE_GS    0x47533031u
#define LP_SHCACHE_STAGE_TCS   0x54433031u
#define LP_SHCACHE_STAGE_TES   0x54453031u
#define LP_SHCACHE_STAGE_TEX   0x54583031u

struct lp_shared_cache;
struct lp_shared_code;

struct lp_shared_cache *
lp_shared_cache_create(void);

void
lp_shared_cache_destroy(struct lp_shared_cache *cache);

struct lp_shared_code *
lp_shared_cache_lookup(struct lp_shared_cache *cache,
                       uint32_t stage_tag,
                       const uint8_t ir_key[32],
                       unsigned num_entries,
                       void *out_entries[LP_SHARED_CACHE_MAX_ENTRIES]);

bool
lp_shared_cache_store(struct lp_shared_cache *cache,
                      uint32_t stage_tag,
                      const uint8_t ir_key[32],
                      const void *elf_data,
                      size_t elf_size,
                      unsigned num_entries,
                      const char *const entry_names[LP_SHARED_CACHE_MAX_ENTRIES]);

bool
lp_shared_code_is_direct_exec(const struct lp_shared_code *code);

void
lp_shared_code_destroy(struct lp_shared_code *code);

#ifdef __cplusplus
}
#endif

#endif /* LP_BLD_SHARED_CACHE_H */
