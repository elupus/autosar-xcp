#include "Xcp_Test.h"

#include <string.h>

/*
 * Dynamic DAQ configuration: list 0 is predefined (XcpMinDaq = 1) with one
 * ODT of two entries, further lists are allocated by the master with
 * FREE_DAQ, ALLOC_DAQ, ALLOC_ODT and ALLOC_ODT_ENTRY. Two event channels,
 * both DAQ and STIM.
 */
static Xcp_OdtEntryType Xcp_TestPredefEntries[2];
static Xcp_OdtType      Xcp_TestPredefOdt[1];
static Xcp_DaqListType  Xcp_TestPredefList[1];

static Xcp_DaqListType* Xcp_TestChannel0Refs[4];
static Xcp_DaqListType* Xcp_TestChannel1Refs[4];

static Xcp_EventChannelType Xcp_TestChannels[2] = {
    {
        .XcpEventChannelNumber              = 0,
        .XcpEventChannelMaxDaqList          = 4,
        .XcpEventChannelTriggeredDaqListRef = Xcp_TestChannel0Refs,
        .XcpEventChannelProperties          = XCP_EVENTCHANNEL_PROPERTY_ALL,
    }, {
        .XcpEventChannelNumber              = 1,
        .XcpEventChannelMaxDaqList          = 4,
        .XcpEventChannelTriggeredDaqListRef = Xcp_TestChannel1Refs,
        .XcpEventChannelProperties          = XCP_EVENTCHANNEL_PROPERTY_ALL,
    }
};

static const Xcp_ConfigType Xcp_TestDynamicCfg = {
    .XcpDaqList         = Xcp_TestPredefList,
    .XcpEventChannel    = Xcp_TestChannels,
    .XcpMinDaq          = 1,
    .XcpMaxEventChannel = 2,
};

static void Xcp_TestDynamicInit(void)
{
    Xcp_TestPredefList[0].XcpMaxOdt   = 1;
    Xcp_TestPredefList[0].XcpOdtCount = 1;
    Xcp_TestPredefList[0].XcpOdt      = Xcp_TestPredefOdt;
    Xcp_TestPredefList[0].XcpParams.Properties = XCP_DAQLIST_PROPERTY_DAQ;
    Xcp_TestPredefOdt[0].XcpMaxOdtEntries = 2;
    Xcp_TestPredefOdt[0].XcpOdtEntry      = Xcp_TestPredefEntries;

    Xcp_TestInitWith(&Xcp_TestDynamicCfg);
    Xcp_TestConnect();
}

#define FREE_DAQ                 XCP_PID_CMD_DAQ_FREE_DAQ
#define ALLOC_DAQ(n)             XCP_PID_CMD_DAQ_ALLOC_DAQ, 0x00, (n), 0x00
#define ALLOC_ODT(daq, n)        XCP_PID_CMD_DAQ_ALLOC_ODT, 0x00, (daq), 0x00, (n)
#define ALLOC_ENTRY(daq, odt, n) XCP_PID_CMD_DAQ_ALLOC_ODT_ENTRY, 0x00, (daq), 0x00, (odt), (n)
#define DAQ_PTR(list, odt, ent)  XCP_PID_CMD_DAQ_SET_DAQ_PTR, 0x00, (list), 0x00, (odt), (ent)
#define DAQ_WRITE(size, addr)    XCP_PID_CMD_DAQ_WRITE_DAQ, 0xFF, (size), \
                                 XCP_MTA_EXTENSION_DEBUG, (addr), 0x00, 0x00, 0x00
#define DAQ_MODE(list, event)    XCP_PID_CMD_DAQ_SET_DAQ_LIST_MODE, 0x00, (list), 0x00, (event), 0x00, 0x01, 0x00
#define DAQ_START(list)          XCP_PID_CMD_DAQ_START_STOP_DAQ_LIST, 0x01, (list), 0x00

/* dynamic configuration, prescaler, overload event; MAX_DAQ; 2 events; MIN_DAQ 1; relative word */
#define PROCESSOR_INFO(max_daq)  XCP_PID_RES, 0x83, (max_daq), 0x00, 0x02, 0x00, 0x01, 0x80

/* Allocate list 1 with one ODT of two entries: 2 bytes at 0x10 and 1 byte at 0x20 */
static void Xcp_TestDynamicAllocList1(void)
{
    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_DAQ(1)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ODT(1, 1)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ENTRY(1, 0, 2)), XCP_PID_RES);
}

static void Xcp_TestDynamicStartList1(void)
{
    memcpy(g_XcpDebugMemory + 0x10, "\xA1\xA2", 2);
    memcpy(g_XcpDebugMemory + 0x20, "\xB1", 1);

    XCP_EXCHANGE((DAQ_PTR(1, 0, 0)), XCP_PID_RES);
    XCP_EXCHANGE((DAQ_WRITE(2, 0x10)), XCP_PID_RES);
    XCP_EXCHANGE((DAQ_WRITE(1, 0x20)), XCP_PID_RES);
    XCP_EXCHANGE((DAQ_MODE(1, 0)), XCP_PID_RES);
    XCP_EXCHANGE((DAQ_START(1)), XCP_PID_RES, 0x00);
}

static void Xcp_TestDaqDynamicProcessorInfo(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((XCP_PID_CMD_DAQ_GET_DAQ_PROCESSOR_INFO), PROCESSOR_INFO(0x01));
}

static void Xcp_TestDaqDynamicAllocAfterPredefinedList(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_DAQ(2)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_DAQ_GET_DAQ_PROCESSOR_INFO), PROCESSOR_INFO(0x03));

    /* the predefined list is kept, the new ones follow it */
    XCP_EXCHANGE((XCP_PID_CMD_DAQ_GET_DAQ_LIST_INFO, 0x00, 0x00, 0x00),
                 XCP_PID_RES, XCP_DAQLIST_PROPERTY_PREDEFINED | XCP_DAQLIST_PROPERTY_DAQ, 0x01, 0x05, 0x00, 0x00);
    assert_ptr_equal(Xcp_TestPredefList[0].XcpNextDaq, Xcp_Config.XcpDaqList->XcpNextDaq);
    for(uint8_t list = 1; list <= 2; list++) {
        XCP_EXCHANGE((XCP_PID_CMD_DAQ_GET_DAQ_LIST_INFO, 0x00, list, 0x00),
                     XCP_PID_RES, XCP_DAQLIST_PROPERTY_DAQ | XCP_DAQLIST_PROPERTY_STIM, 0x00, 0x05, 0xFF, 0xFF);
    }
}

static void Xcp_TestDaqDynamicMeasure(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();
    Xcp_TestDynamicAllocList1();
    Xcp_TestDynamicStartList1();

    Xcp_TestClear();
    Xcp_MainFunction_Channel(0);
    Xcp_TestPump();

    assert_int_equal(Xcp_TestTxCount(), 1);
    XCP_EXPECT_TX(0, 0x00, 0x01, 0x00, 0xA1, 0xA2, 0xB1);
}

static void Xcp_TestDaqDynamicNewEntriesAreEmpty(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();
    Xcp_TestDynamicAllocList1();

    /* bit offset unused, size 0, extension 0, address 0 */
    XCP_EXCHANGE((DAQ_PTR(1, 0, 0)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_DAQ_READ_DAQ),
                 XCP_PID_RES, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00);
    XCP_EXCHANGE((XCP_PID_CMD_DAQ_READ_DAQ),
                 XCP_PID_RES, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00);
}

static void Xcp_TestDaqDynamicUnwrittenOdtIsNotSampled(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();
    Xcp_TestDynamicAllocList1();

    /* entries allocated but never written */
    XCP_EXCHANGE((DAQ_MODE(1, 0)), XCP_PID_RES);
    XCP_EXCHANGE((DAQ_START(1)), XCP_PID_RES, 0x00);

    Xcp_TestClear();
    Xcp_MainFunction_Channel(0);
    Xcp_TestPump();
    assert_int_equal(Xcp_TestTxCount(), 0);
}

static void Xcp_TestDaqDynamicAllocNeedsFree(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((ALLOC_DAQ(1)), XCP_PID_ERR, XCP_ERR_SEQUENCE);
}

static void Xcp_TestDaqDynamicAllocOdtNeedsAllocDaq(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ODT(1, 1)), XCP_PID_ERR, XCP_ERR_SEQUENCE);
}

static void Xcp_TestDaqDynamicPredefinedListIsNotAllocated(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_DAQ(1)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ODT(0, 1)), XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

static void Xcp_TestDaqDynamicFreeAndAllocAgain(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();

    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_DAQ(3)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ODT(1, 2)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ENTRY(1, 0, 3)), XCP_PID_RES);
    XCP_EXCHANGE((ALLOC_ENTRY(1, 1, 1)), XCP_PID_RES);

    /* back to only the predefined list, then a new configuration works */
    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_DAQ_GET_DAQ_PROCESSOR_INFO), PROCESSOR_INFO(0x01));
    Xcp_TestDynamicAllocList1();
    Xcp_TestDynamicStartList1();

    Xcp_TestClear();
    Xcp_MainFunction_Channel(0);
    Xcp_TestPump();
    XCP_EXPECT_TX(0, 0x00, 0x01, 0x00, 0xA1, 0xA2, 0xB1);
}

static void Xcp_TestDaqDynamicFreeWhileRunning(void** state)
{
    (void)state;
    Xcp_TestDynamicInit();
    Xcp_TestDynamicAllocList1();
    Xcp_TestDynamicStartList1();

    /* the freed list is no longer triggered by the event channel */
    XCP_EXCHANGE((FREE_DAQ), XCP_PID_RES);
    assert_int_equal(Xcp_TestChannels[0].XcpEventChannelDaqCount, 0);

    Xcp_TestClear();
    Xcp_MainFunction_Channel(0);
    Xcp_TestPump();
    assert_int_equal(Xcp_TestTxCount(), 0);
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(Xcp_TestDaqDynamicProcessorInfo),
        cmocka_unit_test(Xcp_TestDaqDynamicAllocAfterPredefinedList),
        cmocka_unit_test(Xcp_TestDaqDynamicMeasure),
        cmocka_unit_test(Xcp_TestDaqDynamicNewEntriesAreEmpty),
        cmocka_unit_test(Xcp_TestDaqDynamicUnwrittenOdtIsNotSampled),
        cmocka_unit_test(Xcp_TestDaqDynamicAllocNeedsFree),
        cmocka_unit_test(Xcp_TestDaqDynamicAllocOdtNeedsAllocDaq),
        cmocka_unit_test(Xcp_TestDaqDynamicPredefinedListIsNotAllocated),
        cmocka_unit_test(Xcp_TestDaqDynamicFreeAndAllocAgain),
        cmocka_unit_test(Xcp_TestDaqDynamicFreeWhileRunning),
    };
    return Xcp_TestRun(tests, sizeof(tests) / sizeof(tests[0])) ? 1 : 0;
}
