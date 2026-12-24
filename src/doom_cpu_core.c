/* Keep the hot CPU and cartridge calls visible to the optimizer. CMake
 * selects this file in place of these five units for optimized play only. */
#include "snes/interp816.c"
#include "snes/interp_bridge.c"
#include "cpu_state.c"
#include "snes/cart.c"
#include "snes/superfx.c"
