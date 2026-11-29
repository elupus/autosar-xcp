#include "Xcp_Test.h"

#include <string.h>

/* Built for Ethernet: SHORT_DOWNLOAD carries its data after an 8 byte
 * header, which leaves no room in an 8 byte CAN CTO. */

#define SHORT_DOWNLOAD(count, ext, addr, ...) \
    XCP_PID_CMD_CAL_SHORT_DOWNLOAD, (count), 0x00, (ext), (addr), 0x00, 0x00, 0x00, __VA_ARGS__

static const Xcp_ConfigType Xcp_TestCalLockedCfg = {
    .XcpProtect = XCP_PROTECT_CALPAG,
};

static void Xcp_TestCalibrationInit(void)
{
    Xcp_TestInit();
    Xcp_TestConnect();
    memset(g_XcpDebugMemory, 0xEE, 64);
}

static void Xcp_TestCalibrationShortDownload(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    XCP_EXCHANGE((SHORT_DOWNLOAD(4, XCP_MTA_EXTENSION_DEBUG, 0x10, 0xAA, 0xBB, 0xCC, 0xDD)), XCP_PID_RES);

    const uint8_t expect[] = { 0xEE, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
    assert_memory_equal(g_XcpDebugMemory + 0x0F, expect, sizeof(expect));
}

static void Xcp_TestCalibrationShortDownloadMovesMta(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();
    g_XcpDebugMemory[0x14] = 0x5A;

    /* the MTA continues behind the written block */
    XCP_EXCHANGE((SHORT_DOWNLOAD(4, XCP_MTA_EXTENSION_DEBUG, 0x10, 0xAA, 0xBB, 0xCC, 0xDD)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_STD_UPLOAD, 0x01), XCP_PID_RES, 0x5A);
}

static void Xcp_TestCalibrationShortDownloadLargest(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    /* the data fills the rest of a MAX_CTO packet */
    uint8_t cmd[XCP_MAX_CTO];
    const uint8_t count = XCP_MAX_CTO - 8;
    const uint8_t header[] = { SHORT_DOWNLOAD(count, XCP_MTA_EXTENSION_DEBUG, 0x00, 0x00) };
    memcpy(cmd, header, 8);
    for(int i = 0; i < count; i++)
        cmd[8 + i] = (uint8_t)i;

    Xcp_TestClear();
    Xcp_TestSend(cmd, sizeof(cmd));
    Xcp_TestPump();
    XCP_EXPECT_TX(0, XCP_PID_RES);
    assert_memory_equal(g_XcpDebugMemory, cmd + 8, count);
}

static void Xcp_TestCalibrationShortDownloadTooLong(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    XCP_EXCHANGE((SHORT_DOWNLOAD(XCP_MAX_CTO - 7, XCP_MTA_EXTENSION_DEBUG, 0x10, 0xAA)),
                 XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
}

static void Xcp_TestCalibrationShortDownloadMissingData(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    /* 4 bytes announced, 2 sent */
    XCP_EXCHANGE((SHORT_DOWNLOAD(4, XCP_MTA_EXTENSION_DEBUG, 0x10, 0xAA, 0xBB)),
                 XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
    assert_int_equal(g_XcpDebugMemory[0x10], 0xEE);
}

static void Xcp_TestCalibrationShortDownloadInvalidExtension(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    XCP_EXCHANGE((SHORT_DOWNLOAD(1, 0x42, 0x10, 0xAA)), XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
}

static void Xcp_TestCalibrationShortDownloadReadOnly(void** state)
{
    (void)state;
    Xcp_TestCalibrationInit();

    /* flash can be read but not written through the MTA */
    XCP_EXCHANGE((SHORT_DOWNLOAD(1, XCP_MTA_EXTENSION_FLASH, 0x10, 0xAA)), XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
}

static void Xcp_TestCalibrationShortDownloadLocked(void** state)
{
    (void)state;
    Xcp_TestInitWith(&Xcp_TestCalLockedCfg);
    Xcp_TestConnect();
    memset(g_XcpDebugMemory, 0xEE, 64);

    XCP_EXCHANGE((SHORT_DOWNLOAD(1, XCP_MTA_EXTENSION_DEBUG, 0x10, 0xAA)), XCP_PID_ERR, XCP_ERR_ACCESS_LOCKED);
    assert_int_equal(g_XcpDebugMemory[0x10], 0xEE);
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(Xcp_TestCalibrationShortDownload),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadMovesMta),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadLargest),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadTooLong),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadMissingData),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadInvalidExtension),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadReadOnly),
        cmocka_unit_test(Xcp_TestCalibrationShortDownloadLocked),
    };
    return Xcp_TestRun(tests, sizeof(tests) / sizeof(tests[0])) ? 1 : 0;
}
