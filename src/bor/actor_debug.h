/* Read-only BOR adapter diagnostics. Snapshots contain copies, never owned pointers. Signed: President. */
#ifndef PS_BOR_ACTOR_DEBUG_H
#define PS_BOR_ACTOR_DEBUG_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PsBorActorDebug {
    uint64_t lifetime;
    char model[129], template_id[129], state[32], animation[129];
    int health, initial_health, health_maximum, frame;
    double x, y, vx, vy;
    bool controlled, placed, suspended, grounded, visible, has_platform_body;
    bool has_health_maximum, legacy_training_dummy;
} PsBorActorDebug;
/* Only the isolated automatic actor course can request this transition. Signed: President. */
bool ps_bor_course_defeat(uint64_t lifetime);
/* Engine thread only. Returns total live adapter entries; writes at most capacity snapshots. */
int ps_bor_actor_debug_snapshot(PsBorActorDebug* output, int capacity);
#ifdef __cplusplus
}
#endif
#endif
