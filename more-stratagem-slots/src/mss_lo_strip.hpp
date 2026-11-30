#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

extern uint8_t* g_commitCard;

inline int isFolded(const Panel* p) { return p->stripOk && p->folded; }

inline float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/* How much of the rows under the game's four shows, 0 to 1. foldPos eased at both ends (smoothstep, as the game
 * eases the card's own change of size). */
inline float foldOpen(const Panel* p)
{
    return p->stripOk ? smooth(p->foldPos) : 1.0f;
}

/* How far the strip is in, 0 to 1, eased. */
inline float stripIn(const Panel* p) { return p->stripBuilt ? smooth(p->stripPos) : 0.0f; }

/* In use with collapse on and collapse_rows rows or more. */
inline int stripWanted(const Panel* p) { return p->stripBuilt && g_foldSet && p->rows + 1 >= g_foldRows; }

int isCtlShown(const Panel* p);
void stripDraw(Panel* p);
void buildStrip(Panel* p, uint64_t want, const char* how);

} // namespace mss
