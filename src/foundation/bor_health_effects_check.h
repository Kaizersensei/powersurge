/* Opt-in in-memory legacy health effects diagnostic. Signed: Effects-check. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Positive check count on success, -1 on failure. Error buffer is optional. */
int bsl_bor_health_effects_check(char* error,unsigned capacity);
#ifdef __cplusplus
}
#endif
