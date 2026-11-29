#include "Xcp_Test.h"

#include <string.h>

/* Address of g_XcpDebugMemory[0x10], little endian as Xcp_GetU32 is native */
#define MTA_DEBUG(off) XCP_PID_CMD_STD_SET_MTA, 0x00, 0x00, XCP_MTA_EXTENSION_DEBUG, \
                       (off), 0x00, 0x00, 0x00

static void Xcp_TestMemorySetMtaReplies(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((MTA_DEBUG(0x10)), XCP_PID_RES);
}

static void Xcp_TestMemoryShortUpload(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memcpy(g_XcpDebugMemory + 0x10, "\x01\x02\x03\x04", 4);

    XCP_EXCHANGE((XCP_PID_CMD_STD_SHORT_UPLOAD, 0x03, 0x00, XCP_MTA_EXTENSION_DEBUG, 0x11, 0x00, 0x00, 0x00),
                 XCP_PID_RES, 0x02, 0x03, 0x04);
}

static void Xcp_TestMemoryShortUploadTooLong(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    /* only XCP_MAX_CTO - 1 bytes fit in the reply */
    XCP_EXCHANGE((XCP_PID_CMD_STD_SHORT_UPLOAD, 0x08, 0x00, XCP_MTA_EXTENSION_DEBUG, 0x00, 0x00, 0x00, 0x00),
                 XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
}

static void Xcp_TestMemoryShortUploadInvalidExtension(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((XCP_PID_CMD_STD_SHORT_UPLOAD, 0x01, 0x00, 0x42, 0x00, 0x00, 0x00, 0x00),
                 XCP_PID_ERR, XCP_ERR_CMD_SYNTAX);
}

static void Xcp_TestMemoryUploadSinglePacket(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memcpy(g_XcpDebugMemory + 0x20, "\xA1\xA2\xA3\xA4", 4);

    XCP_EXCHANGE((MTA_DEBUG(0x20)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_STD_UPLOAD, 0x03), XCP_PID_RES, 0xA1, 0xA2, 0xA3);

    /* MTA moved past what was uploaded */
    XCP_EXCHANGE((XCP_PID_CMD_STD_UPLOAD, 0x01), XCP_PID_RES, 0xA4);
}

static void Xcp_TestMemoryUploadBlockMode(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    for(int i = 0; i < 10; i++)
        g_XcpDebugMemory[0x30 + i] = 0xB0 + i;

    XCP_EXCHANGE((MTA_DEBUG(0x30)), XCP_PID_RES);

    /* 10 bytes does not fit one 8 byte CTO, expect 7 + 3 */
    Xcp_TestClear();
    XCP_SEND(XCP_PID_CMD_STD_UPLOAD, 0x0A);
    Xcp_TestPump();
    assert_int_equal(Xcp_TestTxCount(), 2);
    XCP_EXPECT_TX(0, XCP_PID_RES, 0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6);
    XCP_EXPECT_TX(1, XCP_PID_RES, 0xB7, 0xB8, 0xB9);
}

static void Xcp_TestMemoryDownloadSinglePacket(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memset(g_XcpDebugMemory, 0, 64);

    XCP_EXCHANGE((MTA_DEBUG(0x08)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_CAL_DOWNLOAD, 0x04, 0xAA, 0xBB, 0xCC, 0xDD), XCP_PID_RES);

    const uint8_t expect[] = { 0x00, 0xAA, 0xBB, 0xCC, 0xDD, 0x00 };
    assert_memory_equal(g_XcpDebugMemory + 0x07, expect, sizeof(expect));
}

static void Xcp_TestMemoryDownloadWithoutMta(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((XCP_PID_CMD_CAL_DOWNLOAD, 0x01, 0xAA), XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

static void Xcp_TestMemoryDownloadBlockMode(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memset(g_XcpDebugMemory, 0, 64);

    XCP_EXCHANGE((MTA_DEBUG(0x00)), XCP_PID_RES);

    /* 8 bytes: first packet carries 6, no reply until the last arrives */
    Xcp_TestClear();
    XCP_SEND(XCP_PID_CMD_CAL_DOWNLOAD, 0x08, 1, 2, 3, 4, 5, 6);
    Xcp_TestPump();
    assert_int_equal(Xcp_TestTxCount(), 0);

    XCP_EXCHANGE((XCP_PID_CMD_CAL_DOWNLOAD_NEXT, 0x02, 7, 8), XCP_PID_RES);

    const uint8_t expect[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    assert_memory_equal(g_XcpDebugMemory, expect, sizeof(expect));
}

static void Xcp_TestMemoryDownloadBlockModeSequenceError(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((MTA_DEBUG(0x00)), XCP_PID_RES);

    Xcp_TestClear();
    XCP_SEND(XCP_PID_CMD_CAL_DOWNLOAD, 0x08, 1, 2, 3, 4, 5, 6);
    Xcp_TestPump();

    /* 2 bytes remain, master claims 5. Error reply tells how many remain. */
    XCP_EXCHANGE((XCP_PID_CMD_CAL_DOWNLOAD_NEXT, 0x05, 7, 8),
                 XCP_PID_ERR, XCP_ERR_SEQUENCE, 0x02);
}

static void Xcp_TestMemoryBuildChecksum(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memcpy(g_XcpDebugMemory + 0x40, "\x01\x02\x03\x04", 4);

    XCP_EXCHANGE((MTA_DEBUG(0x40)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_STD_BUILD_CHECKSUM, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00),
                 XCP_PID_RES, XCP_CHECKSUM_ADD_11, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x00);
}

static void Xcp_TestMemoryBuildChecksumWraps(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();
    memcpy(g_XcpDebugMemory + 0x40, "\xFF\x02", 2);

    /* ADD_11 is a byte wide sum */
    XCP_EXCHANGE((MTA_DEBUG(0x40)), XCP_PID_RES);
    XCP_EXCHANGE((XCP_PID_CMD_STD_BUILD_CHECKSUM, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00),
                 XCP_PID_RES, XCP_CHECKSUM_ADD_11, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00);
}

static void Xcp_TestMemoryBuildChecksumWithoutMta(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((XCP_PID_CMD_STD_BUILD_CHECKSUM, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00),
                 XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

/* MODIFY_BITS on the 32 bit value at the MTA:
 * A = (A & ~((uint32)(uint16)~MA << S)) ^ ((uint32)MX << S)  */
#define MODIFY_BITS(s, ma, mx) XCP_PID_CMD_CAL_MODIFY_BITS, (s), (ma) & 0xFF, (ma) >> 8, (mx) & 0xFF, (mx) >> 8

static uint32_t Xcp_TestModifyBits(uint32_t value, uint8_t s, uint16_t ma, uint16_t mx)
{
    memcpy(g_XcpDebugMemory + 0x40, &value, sizeof(value));
    XCP_EXCHANGE((MTA_DEBUG(0x40)), XCP_PID_RES);
    XCP_EXCHANGE((MODIFY_BITS(s, ma, mx)), XCP_PID_RES);
    memcpy(&value, g_XcpDebugMemory + 0x40, sizeof(value));
    return value;
}

static void Xcp_TestMemoryModifyBitsClears(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    /* a 0 in the AND mask clears the bit */
    assert_int_equal(Xcp_TestModifyBits(0xFFFFFFFFu, 0, 0xFF00, 0x0000), 0xFFFFFF00u);
}

static void Xcp_TestMemoryModifyBitsToggles(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    /* a 1 in the XOR mask toggles the bit, both masks shifted by S */
    assert_int_equal(Xcp_TestModifyBits(0x12345678u, 8, 0xFFFF, 0x00F0), 0x1234A678u);
}

static void Xcp_TestMemoryModifyBitsUpperHalf(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    assert_int_equal(Xcp_TestModifyBits(0x00000000u, 16, 0xFFFF, 0xABCD), 0xABCD0000u);
    assert_int_equal(Xcp_TestModifyBits(0xFFFFFFFFu, 16, 0x00FF, 0x0000), 0x00FFFFFFu);
}

static void Xcp_TestMemoryModifyBitsClearsAndToggles(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    /* clear bits 8..11, toggle bit 4 */
    assert_int_equal(Xcp_TestModifyBits(0xFFFFFFFFu, 4, 0xFF0F, 0x0001), 0xFFFFF0EFu);
}

static void Xcp_TestMemoryModifyBitsKeepsMta(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    Xcp_TestModifyBits(0x00000000u, 0, 0xFFFF, 0x1234);

    /* the MTA still points at the value */
    XCP_EXCHANGE((XCP_PID_CMD_STD_UPLOAD, 0x04), XCP_PID_RES, 0x34, 0x12, 0x00, 0x00);
}

static void Xcp_TestMemoryModifyBitsWithoutMta(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((MODIFY_BITS(0, 0xFFFF, 0x0001)), XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

static void Xcp_TestMemoryModifyBitsInvalidShift(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((MTA_DEBUG(0x40)), XCP_PID_RES);
    XCP_EXCHANGE((MODIFY_BITS(32, 0xFFFF, 0x0001)), XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

static void Xcp_TestMemoryModifyBitsReadOnly(void** state)
{
    (void)state;
    Xcp_TestInit();
    Xcp_TestConnect();

    XCP_EXCHANGE((XCP_PID_CMD_STD_SET_MTA, 0x00, 0x00, XCP_MTA_EXTENSION_FLASH, 0x40, 0x00, 0x00, 0x00),
                 XCP_PID_RES);
    XCP_EXCHANGE((MODIFY_BITS(0, 0xFFFF, 0x0001)), XCP_PID_ERR, XCP_ERR_OUT_OF_RANGE);
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(Xcp_TestMemorySetMtaReplies),
        cmocka_unit_test(Xcp_TestMemoryShortUpload),
        cmocka_unit_test(Xcp_TestMemoryShortUploadTooLong),
        cmocka_unit_test(Xcp_TestMemoryShortUploadInvalidExtension),
        cmocka_unit_test(Xcp_TestMemoryUploadSinglePacket),
        cmocka_unit_test(Xcp_TestMemoryUploadBlockMode),
        cmocka_unit_test(Xcp_TestMemoryDownloadSinglePacket),
        cmocka_unit_test(Xcp_TestMemoryDownloadWithoutMta),
        cmocka_unit_test(Xcp_TestMemoryDownloadBlockMode),
        cmocka_unit_test(Xcp_TestMemoryDownloadBlockModeSequenceError),
        cmocka_unit_test(Xcp_TestMemoryBuildChecksum),
        cmocka_unit_test(Xcp_TestMemoryBuildChecksumWraps),
        cmocka_unit_test(Xcp_TestMemoryBuildChecksumWithoutMta),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsClears),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsToggles),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsUpperHalf),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsClearsAndToggles),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsKeepsMta),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsWithoutMta),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsInvalidShift),
        cmocka_unit_test(Xcp_TestMemoryModifyBitsReadOnly),
    };
    return Xcp_TestRun(tests, sizeof(tests) / sizeof(tests[0])) ? 1 : 0;
}
