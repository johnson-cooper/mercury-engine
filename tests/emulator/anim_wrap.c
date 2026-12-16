/* Test ELF only (M-040), used by anim.mjs through GNU ld --wrap. It times the
 * fixed step, the clip advance (which sends events and measures root motion) and
 * the joint poses of attached entities with the EE cycle counter, over steps 181
 * to 480. */
#include "p2e/skin.h"
#include <stdio.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_p2e_skins_advance(P2eWorld *, float);
void __real_p2e_skin_joint(const void *, const P2eSkinState *, uint32_t, float *);

static unsigned updates, joints;
static uint64_t update_total, advance_total, joint_total;

static inline uint32_t cycles(void)
{
    uint32_t count;
    __asm__ volatile("sync.p\n\tmfc0 %0, $9" : "=r"(count));
    return count;
}

void __wrap_p2e_skins_advance(P2eWorld *w, float dt)
{
    const uint32_t start = cycles();
    __real_p2e_skins_advance(w, dt);
    advance_total += cycles() - start;
}

void __wrap_p2e_skin_joint(const void *skin, const P2eSkinState *s, uint32_t joint, float *out)
{
    const uint32_t start = cycles();
    __real_p2e_skin_joint(skin, s, joint, out);
    joint_total += cycles() - start;
    ++joints;
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    const uint32_t start = cycles();
    __real_p2e_world_update(w, dt, input);
    update_total += cycles() - start;
    ++updates;
    if (updates == 180) {
        joints = 0;
        update_total = advance_total = joint_total = 0;
    }
    if (updates == 480)
        printf("P2E anim bench update=%u advance=%u joint_calls=%u joint=%u (cycles per step)\n",
               (unsigned)(update_total / 300u), (unsigned)(advance_total / 300u), joints / 300u,
               (unsigned)(joint_total / 300u));
}
