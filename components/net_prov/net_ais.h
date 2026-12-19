/* AIS Radar's settings, net_prov's part for VFO_RADIO=ais (net_ais.c):
 * read with the others at the start, saved by the page and the dial. Only
 * net_prov's own, and the host test's (test/host test_net_ais). */
#ifndef NET_AIS_H
#define NET_AIS_H
#include "kvstore.h"

/* net_prov.c's handle on the settings' namespace: NULL until kvstore is up. */
kv_handle_t net_prov_kv(void);

/* The radar's settings from `h`, at the start. An AISStream.io key the
 * firmware before kept is dropped there, off every copy -- never read. */
void net_ais_load(kv_handle_t h);
#endif
