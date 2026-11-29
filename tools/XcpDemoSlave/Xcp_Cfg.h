/* Configuration of the XCP module for the host demo slave (XCP on Ethernet, UDP) */
#ifndef XCP_CFG_H_
#define XCP_CFG_H_

#include "Std_Types.h"
#include "Xcp_ConfigTypes.h"

#define XCP_PROTOCOL                XCP_PROTOCOL_UDP
#define XCP_DEV_ERROR_DETECT        STD_ON

#define XCP_MAX_RXTX_QUEUE          32
#define XCP_IDENTIFICATION          XCP_IDENTIFICATION_RELATIVE_WORD

#define XCP_FEATURE_BLOCKMODE       STD_ON
#define XCP_FEATURE_PROTECTION      STD_OFF
#define XCP_FEATURE_CALPAG          STD_OFF
#define XCP_FEATURE_DAQ             STD_ON
#define XCP_FEATURE_STIM            STD_OFF
#define XCP_FEATURE_PGM             STD_OFF
#define XCP_FEATURE_DIO             STD_OFF
#define XCP_FEATURE_GET_SLAVE_ID    STD_OFF
#define XCP_FEATURE_DAQSTIM_DYNAMIC STD_ON   /* masters such as pyXCP allocate their DAQ lists */
#define XCP_FEATURE_TRANSMIT_FAST   STD_ON   /* send everything queued on each main function */

#define XCP_TIMESTAMP_SIZE          4
#define XCP_TIMESTAMP_UNIT          XCP_TIMESTAMP_UNIT_1MS
#define XCP_COUNTER_ID              0

#define XCP_PDU_ID_RX               1
#define XCP_PDU_ID_TX               2

#include "XcpOnEth_Cfg.h"

#endif
