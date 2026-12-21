// Opt-in in-memory progress codec diagnostic. Signed: Codec.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Positive check count on success; -1 on failure. Error buffer is optional. */
int bsl_progress_codec_check(char* error, unsigned capacity);
#ifdef __cplusplus
}
#endif
