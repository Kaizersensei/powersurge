/* Graphite. Main-thread timings in milliseconds. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum ps_stage { PS_MANAGERS, PS_GC, PS_UI, PS_SIM, PS_COLLISION, PS_RENDER, PS_TERRAIN, PS_FLIP,
    PS_FRAME, PS_INPUT, PS_GPU, PS_OBSTACLES, PS_SCRIPTS, PS_BOR, PS_PARTICLES, PS_AMBIENT, PS_ACOUSTICS, PS_TIMES, PS_EVENTS=PS_TIMES, PS_DROPPED, PS_UPLOADS, PS_DRAWS,
    PS_VERTICES, PS_TARGETS, PS_AREA, PS_HITS, PS_MASK_PIXELS, PS_DIRECT, PS_COLUMNS };
void ps_perf_input(double timestamp);
void ps_perf_add(int field,double seconds);
void ps_perf_count(int field,double value);
void ps_perf_tick(double start,double gc,double shell,double simulation);
void ps_perf_end(double render_start,unsigned events);
void ps_perf_snapshot(double* latest,double* median,double* p95,double* p99,double* worst);
void ps_perf_reset(void);
unsigned ps_perf_history(double* frames);
void ps_perf_overruns(unsigned* late,unsigned* severe);
#ifdef __cplusplus
}
#endif
