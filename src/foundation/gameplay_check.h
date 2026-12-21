/* In-memory regression of existing legacy single-player roster rules. Signed: Mech. */
#ifndef PS_FOUNDATION_GAMEPLAY_CHECK_H
#define PS_FOUNDATION_GAMEPLAY_CHECK_H
#ifdef __cplusplus
extern "C" {
#endif
/* Positive check count on success; -1 on failure. Error buffer is optional. */
int bsl_gameplay_roster_check(char* error, unsigned capacity);
#ifdef __cplusplus
}
#endif
#endif
