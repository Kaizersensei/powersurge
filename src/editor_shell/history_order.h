// Ordering helpers for native and vector editor history. Signed: President.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t bsl_editor_history_next(void);
uint64_t bsl_editor_history_current(void);
#ifdef __cplusplus
}
#endif
/* 0: none, 1: native, 2: terrain, -1: stale redo. Equal orders denote one shared move. */
static inline int bsl_editor_history_choose(bool redo,uint64_t native_step,uint64_t terrain_step,uint64_t native_applied,uint64_t terrain_applied){
 uint64_t step=0;int selected=0;
 if(native_step&&(!terrain_step||(redo?native_step<=terrain_step:native_step>=terrain_step))){step=native_step;selected=1;}
 else if(terrain_step){step=terrain_step;selected=2;}
 if(redo&&step&&(step<=native_applied||step<=terrain_applied))return -1;
 return selected;
}

/* As above, with the current level document as a third, independently owned history. */
static inline int bsl_editor_history_choose_level(bool redo,uint64_t native_step,uint64_t terrain_step,uint64_t level_step,uint64_t native_applied,uint64_t terrain_applied,uint64_t level_applied){
 uint64_t step=0;int selected=0;
 if(native_step){step=native_step;selected=1;}
 if(terrain_step&&(!step||(redo?terrain_step<step:terrain_step>step))){step=terrain_step;selected=2;}
 if(level_step&&(!step||(redo?level_step<step:level_step>step))){step=level_step;selected=3;}
 if(redo&&step&&(step<=native_applied||step<=terrain_applied||step<=level_applied))return -1;
 return selected;
}
