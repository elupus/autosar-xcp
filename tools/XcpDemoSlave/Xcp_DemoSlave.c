/*
 * Host demo of the XCP slave
 *
 * Runs the XCP module with XCP on Ethernet over UDP and a few simulated
 * signals, so a master such as pyXCP can connect, set up DAQ and measure
 * without an ECU.
 *
 * The signals live in the debug memory of the module (address extension
 * 0xFF), where a master addresses them with small offsets also on a 64 bit
 * host:
 *
 *   0x00 F32 sine         amplitude * sin, at frequency
 *   0x04 F32 cosine       amplitude * cos, at frequency
 *   0x08 U16 sawtooth     0 .. 1000 over 2 s
 *   0x0A U8  square       0 / 1 at 0.5 Hz
 *   0x0C U32 counter      +1 per 10 ms
 *   0x10 F32 temperature  slow random walk around the setpoint
 *
 * and the parameters a master can calibrate (write) to change them:
 *
 *   0x20 F32 amplitude    1.0
 *   0x24 F32 frequency    1.0 Hz
 *   0x28 F32 setpoint     40.0
 *
 * Event channel 0 ("10ms") and 1 ("100ms") trigger DAQ.
 *
 * Usage: xcp_demo_slave [port]       (default 5555)
 */
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "Xcp.h"
#include "Xcp_Internal.h"
#include "XcpOnEth_Cbk.h"
#include "SoAdIf.h"
#include "Det.h"
#include "Os.h"

#define XCP_DEMO_DEFAULT_PORT 5555
#define XCP_DEMO_MAX_DAQ      8

#define XCP_DEMO_SINE         0x00
#define XCP_DEMO_COSINE       0x04
#define XCP_DEMO_SAWTOOTH     0x08
#define XCP_DEMO_SQUARE       0x0A
#define XCP_DEMO_COUNTER      0x0C
#define XCP_DEMO_TEMPERATURE  0x10

#define XCP_DEMO_AMPLITUDE    0x20
#define XCP_DEMO_FREQUENCY    0x24
#define XCP_DEMO_SETPOINT     0x28

extern uint8_t g_XcpDebugMemory[1024];

static int                Xcp_DemoSocket = -1;
static struct sockaddr_in Xcp_DemoMaster;
static int                Xcp_DemoHaveMaster;
static volatile int       Xcp_DemoRunning = 1;
static uint64_t           Xcp_DemoEventTime;   /* ms, time of the event being processed */

/* --------------------------------- time ---------------------------------- */

static uint64_t Xcp_DemoNowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

/* Time base of the DAQ timestamps, XCP_TIMESTAMP_UNIT_1MS. This is the time
 * the signals were computed for, not when the late event got processed, so
 * the timestamps match the samples. */
int GetCounterValue(CounterType id, TickType* value)
{
    (void)id;
    *value = (TickType)Xcp_DemoEventTime;
    return 0;
}

/* ----------------------------- lower layers ------------------------------ */

Std_ReturnType SoAdIf_Transmit(PduIdType SoAdSrcPduId, const PduInfoType* SoAdSrcPduInfoPtr)
{
    (void)SoAdSrcPduId;
    if(!Xcp_DemoHaveMaster)
        return E_NOT_OK;

    ssize_t n = sendto(Xcp_DemoSocket, SoAdSrcPduInfoPtr->SduDataPtr, SoAdSrcPduInfoPtr->SduLength, 0,
                       (const struct sockaddr*)&Xcp_DemoMaster, sizeof(Xcp_DemoMaster));
    return n == (ssize_t)SoAdSrcPduInfoPtr->SduLength ? E_OK : E_NOT_OK;
}

Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId, uint8 ApiId, uint8 ErrorId)
{
    fprintf(stderr, "Det: module %u instance %u api 0x%02x error 0x%02x\n",
            ModuleId, InstanceId, ApiId, ErrorId);
    return E_OK;
}

/* Pass every received datagram to the transport, it holds one XCP frame */
static void Xcp_DemoReceive(void)
{
    for(;;) {
        uint8 buf[1500];
        struct sockaddr_in from;
        socklen_t fromlen = sizeof(from);
        ssize_t n = recvfrom(Xcp_DemoSocket, buf, sizeof(buf), MSG_DONTWAIT,
                             (struct sockaddr*)&from, &fromlen);
        if(n < 0) {
            if(errno != EAGAIN && errno != EWOULDBLOCK)
                perror("recvfrom");
            return;
        }

        /* replies go to whoever talked to us last */
        Xcp_DemoMaster     = from;
        Xcp_DemoHaveMaster = 1;

        PduInfoType pdu = { .SduDataPtr = buf, .SduLength = (PduLengthType)n };
        Xcp_SoAdIfRxIndication(XCP_PDU_ID_RX, &pdu);
    }
}

/* -------------------------------- signals -------------------------------- */

static void Xcp_DemoPut(unsigned offset, const void* value, size_t size)
{
    memcpy(g_XcpDebugMemory + offset, value, size);
}

static float Xcp_DemoGetF32(unsigned offset)
{
    float value;
    memcpy(&value, g_XcpDebugMemory + offset, sizeof(value));
    return value;
}

static void Xcp_DemoInitParameters(void)
{
    float amplitude = 1.0f, frequency = 1.0f, setpoint = 40.0f;
    Xcp_DemoPut(XCP_DEMO_AMPLITUDE, &amplitude, sizeof(amplitude));
    Xcp_DemoPut(XCP_DEMO_FREQUENCY, &frequency, sizeof(frequency));
    Xcp_DemoPut(XCP_DEMO_SETPOINT,  &setpoint,  sizeof(setpoint));
}

/* Called every 10 ms */
static void Xcp_DemoUpdateSignals(uint64_t ms)
{
    static uint32 counter;
    static float  temperature = 40.0f;
    static double phase;

    float amplitude = Xcp_DemoGetF32(XCP_DEMO_AMPLITUDE);
    float frequency = Xcp_DemoGetF32(XCP_DEMO_FREQUENCY);
    float setpoint  = Xcp_DemoGetF32(XCP_DEMO_SETPOINT);

    /* accumulate the phase so a new frequency continues the wave */
    phase = fmod(phase + 2.0 * M_PI * frequency * 0.010, 2.0 * M_PI);

    float  sine   = amplitude * (float)sin(phase);
    float  cosine = amplitude * (float)cos(phase);
    uint16 saw    = (uint16)((ms % 2000u) / 2u);
    uint8  square = (uint8)((ms / 1000u) % 2u);

    temperature += ((float)rand() / (float)RAND_MAX - 0.5f) * 0.2f;
    temperature += (setpoint - temperature) * 0.01f;
    counter++;

    Xcp_DemoPut(XCP_DEMO_SINE,        &sine,        sizeof(sine));
    Xcp_DemoPut(XCP_DEMO_COSINE,      &cosine,      sizeof(cosine));
    Xcp_DemoPut(XCP_DEMO_SAWTOOTH,    &saw,         sizeof(saw));
    Xcp_DemoPut(XCP_DEMO_SQUARE,      &square,      sizeof(square));
    Xcp_DemoPut(XCP_DEMO_COUNTER,     &counter,     sizeof(counter));
    Xcp_DemoPut(XCP_DEMO_TEMPERATURE, &temperature, sizeof(temperature));
}

/* ------------------------------ configuration ---------------------------- */

static Xcp_DaqListType* Xcp_DemoChannel10msRefs [XCP_DEMO_MAX_DAQ];
static Xcp_DaqListType* Xcp_DemoChannel100msRefs[XCP_DEMO_MAX_DAQ];

static Xcp_EventChannelType Xcp_DemoChannels[] = {
    {
        .XcpEventChannelNumber              = 0,
        .XcpEventChannelMaxDaqList          = XCP_DEMO_MAX_DAQ,
        .XcpEventChannelTriggeredDaqListRef = Xcp_DemoChannel10msRefs,
        .XcpEventChannelName                = "10ms",
        .XcpEventChannelProperties          = XCP_EVENTCHANNEL_PROPERTY_DAQ,
        .XcpEventChannelUnit                = XCP_TIMESTAMP_UNIT_1MS,
        .XcpEventChannelRate                = 10,
    }, {
        .XcpEventChannelNumber              = 1,
        .XcpEventChannelMaxDaqList          = XCP_DEMO_MAX_DAQ,
        .XcpEventChannelTriggeredDaqListRef = Xcp_DemoChannel100msRefs,
        .XcpEventChannelName                = "100ms",
        .XcpEventChannelProperties          = XCP_EVENTCHANNEL_PROPERTY_DAQ,
        .XcpEventChannelUnit                = XCP_TIMESTAMP_UNIT_1MS,
        .XcpEventChannelRate                = 100,
    },
};

static const Xcp_ConfigType Xcp_DemoConfig = {
    .XcpEventChannel    = Xcp_DemoChannels,
    .XcpMaxEventChannel = sizeof(Xcp_DemoChannels) / sizeof(Xcp_DemoChannels[0]),
    .XcpInfo            = { .XcpCaption = "autosar-xcp host demo" },
};

/* ---------------------------------- main --------------------------------- */

static void Xcp_DemoStop(int sig)
{
    (void)sig;
    Xcp_DemoRunning = 0;
}

int main(int argc, char** argv)
{
    int port = argc > 1 ? atoi(argv[1]) : XCP_DEMO_DEFAULT_PORT;

    Xcp_DemoSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if(Xcp_DemoSocket < 0) {
        perror("socket");
        return 1;
    }
    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if(bind(Xcp_DemoSocket, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }

    signal(SIGINT,  Xcp_DemoStop);
    signal(SIGTERM, Xcp_DemoStop);

    Xcp_DemoInitParameters();
    Xcp_Init(&Xcp_DemoConfig);
    printf("XCP demo slave on UDP port %d, signals in address extension 0xFF\n", port);
    fflush(stdout);

    uint64_t next = Xcp_DemoNowMs();
    while(Xcp_DemoRunning) {
        struct pollfd pfd = { .fd = Xcp_DemoSocket, .events = POLLIN };
        poll(&pfd, 1, 1);
        Xcp_DemoReceive();

        /* the 10 ms event, and every 10th time the 100 ms event */
        for(uint64_t now = Xcp_DemoNowMs(); now >= next; next += 10) {
            Xcp_DemoEventTime = next;
            Xcp_DemoUpdateSignals(next);
            Xcp_MainFunction_Channel(0);
            if(next % 100u < 10u)
                Xcp_MainFunction_Channel(1);
        }

        Xcp_MainFunction();
    }

    Xcp_Disconnect();
    close(Xcp_DemoSocket);
    printf("XCP demo slave stopped\n");
    return 0;
}
