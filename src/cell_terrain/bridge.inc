#include "../walls/runtime.h"
/* Read-only edit/play safety guard; no second actor controller. Signed: President. */
#include "../cell_terrain/native.h"
bool bsl_cell_actors_clear(void) {
 obstaclemap_t* map=obstaclemap_create();bsl_cell_obstacles(map);ps_walls_obstacles(map);obstaclemap_build(map);
 bool clear=true;
 for(int i=0;i<64&&clear;i++)if(slots[i]&&slots[i]->placed&&slots[i]->a.health>0)
  clear=body_clear(slots[i],map,slots[i]->a.x,slots[i]->a.y);
 obstaclemap_destroy(map);return clear;
}

/* Vector terrain must be sampled around each actor, independently of the editor camera. */
bool bsl_vector_actors_clear(void) {
 for(int i=0;i<64;i++)if(slots[i]&&slots[i]->placed&&slots[i]->a.health>0){
  struct checkpoint_terrain_t* query=level_checkpoint_terrain_create(v2d_new(slots[i]->a.x,slots[i]->a.y));
  if(!query)return false;
  bool clear=body_clear(slots[i],level_checkpoint_terrain_map(query),slots[i]->a.x,slots[i]->a.y);
  level_checkpoint_terrain_destroy(query);
  if(!clear)return false;
 }
 return true;
}