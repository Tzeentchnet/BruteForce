/* Polygon offset for filled triangles, shared by the GPU renderers. */
#ifndef BRUTEFORCE_POLYGON_OFFSET_H
#define BRUTEFORCE_POLYGON_OFFSET_H

#include <math.h>
#include <stdint.h>
#include <string.h>

uint32_t nv2a_backend_reg(uint32_t method);

/* 1 with SET_POLYGON_OFFSET_SCALE_FACTOR and SET_POLYGON_OFFSET_BIAS while
 * SET_POLY_OFFSET_FILL_ENABLE is on and one of them moves something. A drawn
 * depth moves by factor times the steeper depth slope per guest pixel, plus
 * bias steps of the depth buffer. */
static inline int nv2a_polygon_offset(float *factor, float *bias)
{
    uint32_t raw[2];

    if (!(nv2a_backend_reg(0x0338) & 1))
        return 0;
    raw[0] = nv2a_backend_reg(0x0384);
    raw[1] = nv2a_backend_reg(0x0388);
    memcpy(factor, &raw[0], sizeof *factor);
    memcpy(bias, &raw[1], sizeof *bias);
    return isfinite(*factor) && isfinite(*bias) && (*factor != 0.0f || *bias != 0.0f);
}

#endif
