/*
 * OTA simulation node. node_id 1 is the border router (RPL root, TSCH
 * coordinator, image source); all other nodes are ordinary 6TiSCH nodes.
 */
#include "contiki.h"
#include "net/routing/routing.h"
#include "net/netstack.h"
#include "sys/node-id.h"
#include "ota.h"

#define BR_NODE_ID 1

void tsch_stale_watchdog_init(void);

/*---------------------------------------------------------------------------*/
PROCESS(ota_node_process, "OTA node");
AUTOSTART_PROCESSES(&ota_node_process);
/*---------------------------------------------------------------------------*/
PROCESS_THREAD(ota_node_process, ev, data)
{
  PROCESS_BEGIN();

  if(node_id == BR_NODE_ID) {
    NETSTACK_ROUTING.root_start();
  }
  NETSTACK_MAC.on();
  tsch_stale_watchdog_init();
  ota_init(node_id == BR_NODE_ID);

  PROCESS_END();
}
/*---------------------------------------------------------------------------*/
