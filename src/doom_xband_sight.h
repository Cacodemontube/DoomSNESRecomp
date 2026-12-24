#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct SuperFx;
/* Run only the native BSP/portal sight utility on a private core/RAM copy.
 * No full rendering pass and no authoritative register/RAM changes. A zero
 * return is unsupported/failed; on success visible is a Boolean. */
int DoomXbandSight(const struct SuperFx *fx,unsigned source,unsigned target,int *visible);
typedef struct DoomXbandTarget {
    unsigned present;
    unsigned char object[26],list[8];
} DoomXbandTarget;
/* Private native projection and target-angle/distance generation for one
 * opponent. Source must be the selected actor (its eye height is live).
 * The caller may publish the result into native scratch $9a30/$7180. */
int DoomXbandTargetBuild(const struct SuperFx *fx,unsigned source,unsigned target,DoomXbandTarget *out);
enum { DOOM_XBAND_TARGET_CAPACITY=28 };
typedef struct DoomXbandTargets {
    unsigned count;
    unsigned char objects[DOOM_XBAND_TARGET_CAPACITY*26];
    unsigned char list[DOOM_XBAND_TARGET_CAPACITY*6+2];
} DoomXbandTargets;
/* Canonical native aim geometry for either view, including shootable fixed
 * props. required_flags is native FireTarget (a0) or FireTarget2 (e0). */
int DoomXbandTargetsBuild(const struct SuperFx *fx,unsigned source,unsigned required_flags,DoomXbandTargets *out);
#ifdef __cplusplus
}
#endif
