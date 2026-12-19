#include "../../../components/icom_client/icom_pcm.h"
#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed: %s\n", #x); return 1; } } while (0)

int main(void)
{
    /* The two payloads captured from an IC-7300MK2, without UDP headers. */
    int16_t pcm[961];
    CHECK(ICOM_PCM_MAX * 2 == 1364);
    CHECK((960 - ICOM_PCM_MAX) * 2 == 556);
    for (int i = 0; i < 480; i++) pcm[i] = 4*i;
    pcm[960] = 1234;
    icom_pcm_double(pcm, 480, -4);
    for (int i = 0; i < 960; i++) CHECK(pcm[i] == 2*i - 2);
    CHECK(pcm[960] == 1234);
    CHECK(icom_pcm_half(pcm, 682) == 341);
    CHECK(icom_pcm_half(pcm + 682, 278) == 139);
    for (int i = 0; i < 480; i++)
        CHECK(pcm[i < 341 ? i : i + 341] == 4*i - 1);
    int16_t edge[] = { INT16_MIN, INT16_MAX, 0, 0 };
    icom_pcm_double(edge, 2, INT16_MIN);
    CHECK(edge[0] == INT16_MIN && edge[1] == INT16_MIN);
    CHECK(edge[2] == 0 && edge[3] == INT16_MAX);
    CHECK(icom_pcm_half(edge, 4) == 2 && edge[0] == INT16_MIN);
    return 0;
}
