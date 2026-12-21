/* Selected BORController bindings, read-only metadata. Signed: Script-map. */
#ifndef PS_BOR_ACTOR_OPERATIONS_H
#define PS_BOR_ACTOR_OPERATIONS_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Static string pointers remain valid for the process lifetime. Not a complete command list. */
typedef struct PsBorOperation { const char* name; unsigned arity; const char* description; } PsBorOperation;
bool ps_bor_operation_at(unsigned index, PsBorOperation* out);
#ifdef __cplusplus
}
#endif
#endif
