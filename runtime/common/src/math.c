#include <math.h>
#include <string.h>
#include "p2e/runtime.h"

void p2e_mat4_identity(P2eMat4 *out)
{
    memset(out, 0, sizeof *out);
    out->m[0] = out->m[5] = out->m[10] = out->m[15] = 1.0f;
}

void p2e_mat4_mul(P2eMat4 *out, const P2eMat4 *a, const P2eMat4 *b)
{
    P2eMat4 r;
    int c, row;
    for (c = 0; c < 4; c++) {
        for (row = 0; row < 4; row++) {
            r.m[c * 4 + row] = a->m[row] * b->m[c * 4] + a->m[4 + row] * b->m[c * 4 + 1] +
                               a->m[8 + row] * b->m[c * 4 + 2] + a->m[12 + row] * b->m[c * 4 + 3];
        }
    }
    *out = r;
}

void p2e_mat4_from_trs(P2eMat4 *out, const float t[3], const float q[4], const float s[3])
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    float *m = out->m;
    m[0] = (1.0f - 2.0f * (y * y + z * z)) * s[0];
    m[1] = (2.0f * (x * y + z * w)) * s[0];
    m[2] = (2.0f * (x * z - y * w)) * s[0];
    m[4] = (2.0f * (x * y - z * w)) * s[1];
    m[5] = (1.0f - 2.0f * (x * x + z * z)) * s[1];
    m[6] = (2.0f * (y * z + x * w)) * s[1];
    m[8] = (2.0f * (x * z + y * w)) * s[2];
    m[9] = (2.0f * (y * z - x * w)) * s[2];
    m[10] = (1.0f - 2.0f * (x * x + y * y)) * s[2];
    m[3] = m[7] = m[11] = 0.0f;
    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
    m[15] = 1.0f;
}

int p2e_mat4_inverse_affine(P2eMat4 *out, const P2eMat4 *in)
{
    const float *m = in->m;
    const float c0 = m[5] * m[10] - m[9] * m[6];
    const float c1 = m[9] * m[2] - m[1] * m[10];
    const float c2 = m[1] * m[6] - m[5] * m[2];
    const float det = m[0] * c0 + m[4] * c1 + m[8] * c2;
    P2eMat4 r;
    float id;
    int i;
    if (fabsf(det) < 1e-12f) return 0;
    id = 1.0f / det;
    r.m[0] = c0 * id;
    r.m[1] = c1 * id;
    r.m[2] = c2 * id;
    r.m[4] = (m[8] * m[6] - m[4] * m[10]) * id;
    r.m[5] = (m[0] * m[10] - m[8] * m[2]) * id;
    r.m[6] = (m[4] * m[2] - m[0] * m[6]) * id;
    r.m[8] = (m[4] * m[9] - m[8] * m[5]) * id;
    r.m[9] = (m[8] * m[1] - m[0] * m[9]) * id;
    r.m[10] = (m[0] * m[5] - m[4] * m[1]) * id;
    for (i = 0; i < 3; i++) r.m[12 + i] = -(r.m[i] * m[12] + r.m[4 + i] * m[13] + r.m[8 + i] * m[14]);
    r.m[3] = r.m[7] = r.m[11] = 0.0f;
    r.m[15] = 1.0f;
    *out = r;
    return 1;
}
