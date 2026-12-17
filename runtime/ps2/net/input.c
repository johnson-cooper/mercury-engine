#include "network.h"

#if P2E_FEATURE_NETWORK

static int16_t axis(float value)
{
    const float scaled = value * 32767.0f;
    return (int16_t)(scaled > 32767.0f ? 32767.0f : scaled < -32767.0f ? -32767.0f : scaled);
}

P2eNetInputSample network_held(P2eWorld *world, const P2eInput *input)
{
    (void)world;
    return (P2eNetInputSample){
        .buttons = (uint16_t)input->buttons,
        .left_x = axis(input->left_x), .left_y = axis(input->left_y),
        .right_x = axis(input->right_x), .right_y = axis(input->right_y)};
}

#endif
