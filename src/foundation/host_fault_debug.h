/* Read-only engine-thread host fault counters. Signed: Fault-test. */
#ifndef BSL_HOST_FAULT_DEBUG_H
#define BSL_HOST_FAULT_DEBUG_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct BslHostFaultSnapshot {
 uint64_t boundary_faults; /* Exceptions caught by guarded bodies. */
 uint64_t nested_recovery_faults; /* Boundary faults occurring while recovery runs. */
 uint64_t recovery_step_exceptions; /* Exceptions caught by the recovery step wrapper. */
} BslHostFaultSnapshot;
/* Copies saturating process-lifetime counters; engine thread only. No reset. */
void bsl_host_fault_snapshot(BslHostFaultSnapshot* out);
#ifdef __cplusplus
}
#endif
#endif
