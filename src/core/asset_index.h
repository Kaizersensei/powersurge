#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int ps_project_pngs(const char* folder,int (*callback)(const char*,void*),void* data);
#ifdef __cplusplus
}
#endif
