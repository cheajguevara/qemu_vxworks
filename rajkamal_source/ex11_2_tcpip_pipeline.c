/*
 * Raj Kamal - Embedded Systems (2nd Ed), Chapter 11, Example 11.2
 * 6-Task TCP/UDP/IP/Network-Driver Pipeline on VxWorks 7 (RTP)
 *
 * Tasks:
 *   1. Task_StrCheck    (prio 120) - checks application string availability
 *   2. Task_OutStream   (prio 121) - pads & queues application stream
 *   3. Task_TCPSegment  (prio 122) - prepends TCP header + 16-bit checksum
 *   4. Task_UDPDatagram (prio 122) - prepends UDP header + 16-bit checksum
 *   5. Task_IPPktStream (prio 123) - prepends IPv4 header
 *   6. Task_NetworkDrv  (prio 124) - frames packet & prints hex dump
 *
 * Build:
 *   wr-cc -rtp ex11_2_tcpip_pipeline.c -static -o ex11_tcpip.vxe
 */

#include <vxWorks.h>
#include <taskLib.h>
#include <semLib.h>
#include <msgQLib.h>
#include <stdio.h>
#include <string.h>

#define BLK_SIZE        64
#define MAX_Q_MSGS      8
#define MAX_PKT_BYTES   256

static SEM_ID semSTAF;        /* Application -> Task_StrCheck      */
static SEM_ID semFlag1;       /* Task_StrCheck -> Task_OutStream   */
static SEM_ID semFlag2;       /* Task_NetworkDrv -> Task_OutStream */
static SEM_ID semTCPFlag;     /* Selects TCP path                  */
static SEM_ID semUDPFlag;     /* Selects UDP path                  */
static SEM_ID semPktFlag;     /* Task_IPPktStream -> Task_NetDrv   */
static SEM_ID semFinishFlag;  /* Task_NetworkDrv -> Application    */
static SEM_ID semMKey1;       /* Mutex protecting shared streams   */

static MSG_Q_ID qStreamInputID;
static MSG_Q_ID qPktInputID;

static char appInput[BLK_SIZE];
static volatile int stopPipeline = 0;

static unsigned short checksum16(const unsigned char *buf, int len)
{
    unsigned long sum = 0;
    int i;
    for (i = 0; i + 1 < len; i += 2)
        sum += ((unsigned short)buf[i] << 8) | buf[i + 1];
    if (len & 1)
        sum += ((unsigned short)buf[len - 1] << 8);
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return (unsigned short)(~sum);
}

static int Task_StrCheck(void)
{
    while (!stopPipeline)
    {
        if (semTake(semSTAF, 20) == OK)
        {
            printf("[1.StrCheck]   String ready: '%s'\n", appInput);
            semGive(semFlag1);
        }
    }
    return 0;
}

static int Task_OutStream(void)
{
    char padded[BLK_SIZE];
    while (!stopPipeline)
    {
        if (semTake(semFlag1, 20) == OK)
        {
            semTake(semMKey1, WAIT_FOREVER);
            memset(padded, 0, sizeof(padded));
            snprintf(padded, sizeof(padded), "%s", appInput);
            semTake(semFlag2, WAIT_FOREVER);
            msgQSend(qStreamInputID, padded, (UINT)strlen(padded) + 1,
                     WAIT_FOREVER, MSG_PRI_NORMAL);
            printf("[2.OutStream]  Queued %d bytes -> Transport\n", (int)strlen(padded) + 1);
            semGive(semMKey1);
            /* Trigger UDP for this demo (change to semTCPFlag to test TCP) */
            semGive(semUDPFlag);
        }
    }
    return 0;
}

static int Task_TCPSegment(void)
{
    unsigned char payload[BLK_SIZE];
    unsigned char seg[MAX_PKT_BYTES];
    while (!stopPipeline)
    {
        if (semTake(semTCPFlag, 20) == OK)
        {
            int n = (int)msgQReceive(qStreamInputID, (char *)payload, sizeof(payload), WAIT_FOREVER);
            if (n > 0)
            {
                unsigned short csum = checksum16(payload, n);
                memset(seg, 0, 20);
                seg[0] = 0x1F; seg[1] = 0x90; /* src port 8080 */
                seg[2] = 0x00; seg[3] = 0x50; /* dst port 80   */
                seg[12] = 0x50;               /* 20-byte hdr   */
                seg[16] = (unsigned char)(csum >> 8);
                seg[17] = (unsigned char)(csum & 0xFF);
                memcpy(seg + 20, payload, (size_t)n);
                msgQSend(qStreamInputID, (char *)seg, (UINT)(20 + n),
                         WAIT_FOREVER, MSG_PRI_URGENT);
                printf("[3.TCP]        Added 20B TCP header (csum=0x%04X)\n", csum);
                semGive(semPktFlag);
            }
        }
    }
    return 0;
}

static int Task_UDPDatagram(void)
{
    unsigned char payload[BLK_SIZE];
    unsigned char dgram[MAX_PKT_BYTES];
    while (!stopPipeline)
    {
        if (semTake(semUDPFlag, 20) == OK)
        {
            int n = (int)msgQReceive(qStreamInputID, (char *)payload, sizeof(payload), WAIT_FOREVER);
            if (n > 0)
            {
                unsigned short len = (unsigned short)(8 + n);
                unsigned short csum = checksum16(payload, n);
                dgram[0] = 0x13; dgram[1] = 0x88; /* src port 5000 */
                dgram[2] = 0x13; dgram[3] = 0x89; /* dst port 5001 */
                dgram[4] = (unsigned char)(len >> 8);
                dgram[5] = (unsigned char)(len & 0xFF);
                dgram[6] = (unsigned char)(csum >> 8);
                dgram[7] = (unsigned char)(csum & 0xFF);
                memcpy(dgram + 8, payload, (size_t)n);
                msgQSend(qStreamInputID, (char *)dgram, (UINT)len,
                         WAIT_FOREVER, MSG_PRI_URGENT);
                printf("[3.UDP]        Added 8B UDP header (len=%u, csum=0x%04X)\n", len, csum);
                semGive(semPktFlag);
            }
        }
    }
    return 0;
}

static int Task_IPPktStream(void)
{
    unsigned char seg[MAX_PKT_BYTES];
    unsigned char pkt[MAX_PKT_BYTES];
    while (!stopPipeline)
    {
        if (semTake(semPktFlag, 20) == OK)
        {
            int n = (int)msgQReceive(qStreamInputID, (char *)seg, sizeof(seg), WAIT_FOREVER);
            if (n > 0)
            {
                unsigned short totalLen = (unsigned short)(20 + n);
                memset(pkt, 0, 20);
                pkt[0] = 0x45; /* IPv4, IHL=5 */
                pkt[2] = (unsigned char)(totalLen >> 8);
                pkt[3] = (unsigned char)(totalLen & 0xFF);
                pkt[8] = 64;   /* TTL */
                pkt[9] = 17;   /* UDP */
                /* Src 10.0.2.15 -> Dst 10.0.2.2 */
                pkt[12] = 10; pkt[13] = 0; pkt[14] = 2; pkt[15] = 15;
                pkt[16] = 10; pkt[17] = 0; pkt[18] = 2; pkt[19] = 2;
                memcpy(pkt + 20, seg, (size_t)n);
                msgQSend(qPktInputID, (char *)pkt, (UINT)totalLen,
                         WAIT_FOREVER, MSG_PRI_NORMAL);
                printf("[4.IP]         Added 20B IPv4 header (total=%uB)\n", totalLen);
                semGive(semFlag2);
            }
        }
    }
    return 0;
}

static int Task_NetworkDrv(void)
{
    unsigned char pkt[MAX_PKT_BYTES];
    while (!stopPipeline)
    {
        int n = (int)msgQReceive(qPktInputID, (char *)pkt, sizeof(pkt), 20);
        if (n > 0)
        {
            int i;
            printf("[5.NetDrv]     Transmitting %d-byte frame: ", n);
            for (i = 0; i < (n < 16 ? n : 16); i++)
                printf("%02X ", pkt[i]);
            printf("...\n");
            semGive(semFinishFlag);
        }
    }
    return 0;
}

int main(void)
{
    const char *msgs[] = { "GET /status HTTP/1.1", "TEMP=28.5C", "MOTOR=OK" };
    int i;

    printf("=== Raj Kamal Ch.11 (Example 11.2) TCP/IP Pipeline on VxWorks 7 ===\n");

    semSTAF       = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semFlag1      = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semFlag2      = semBCreate(SEM_Q_PRIORITY, SEM_FULL);
    semTCPFlag    = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semUDPFlag    = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semPktFlag    = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semFinishFlag = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semMKey1      = semMCreate(SEM_Q_PRIORITY | SEM_INVERSION_SAFE);

    qStreamInputID = msgQCreate(MAX_Q_MSGS, MAX_PKT_BYTES, MSG_Q_FIFO);
    qPktInputID    = msgQCreate(MAX_Q_MSGS, MAX_PKT_BYTES, MSG_Q_FIFO);

    taskSpawn("tStrCheck",   120, 0, 8192, (FUNCPTR)Task_StrCheck,   0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tOutStream",  121, 0, 8192, (FUNCPTR)Task_OutStream,  0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tTCPSeg",     122, 0, 8192, (FUNCPTR)Task_TCPSegment, 0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tUDPDgram",   122, 0, 8192, (FUNCPTR)Task_UDPDatagram,0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tIPPkt",      123, 0, 8192, (FUNCPTR)Task_IPPktStream,0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tNetDrv",     124, 0, 8192, (FUNCPTR)Task_NetworkDrv, 0,0,0,0,0,0,0,0,0,0);

    for (i = 0; i < 3; i++)
    {
        snprintf(appInput, sizeof(appInput), "%s", msgs[i]);
        semGive(semSTAF);
        semTake(semFinishFlag, WAIT_FOREVER);
        printf("--- Frame %d complete ---\n", i + 1);
        taskDelay(20);
    }

    stopPipeline = 1;
    taskDelay(40);
    printf("=== Pipeline finished ===\n");
    return 0;
}
