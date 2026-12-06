#ifndef LPZ_PAD_CHAIN_H
#define LPZ_PAD_CHAIN_H
#include <stdint.h>

enum lpz_pad_action { LPZ_PAD_SKIP, LPZ_PAD_INSTALL, LPZ_PAD_REUSE };
struct lpz_pad_plan { enum lpz_pad_action action; uint64_t next; };

static inline struct lpz_pad_plan lpz_pad_plan(uint64_t current, uint64_t mine, uint64_t system,
        int reuse_ok, uint64_t prior_next) {
  if (current && current != mine && current == system)
    return (struct lpz_pad_plan){ LPZ_PAD_INSTALL, current };
  if (reuse_ok && prior_next && prior_next != mine && (!system || prior_next == system) &&
      current && (current == mine || (current != system && current != prior_next)))
    return (struct lpz_pad_plan){ LPZ_PAD_REUSE, prior_next };
  return (struct lpz_pad_plan){ LPZ_PAD_SKIP, system == mine ? 0 : system };
}
#endif
