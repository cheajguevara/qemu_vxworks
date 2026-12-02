/*
 * Raj Kamal - Embedded Systems (2nd Ed), Ch. 1 & Ch. 11 (ACVM Case Study)
 * Automatic Coffee / Chocolate Vending Machine on VxWorks 7 (RTP)
 *
 * Tasks (ported from Ch. 11 Table 11.2):
 *   - Task_ReadPorts    (prio 105) : reads coin/item commands from TCP or stdin
 *   - Task_Collect      (prio 108) : checks amount >= item cost
 *   - Task_Deliver      (prio 110) : dispenses drink/chocolate
 *   - Task_ExcessRefund (prio 112) : refunds excess change
 *   - Task_Display      (prio 115) : sends LCD display updates to host/console
 *
 * Build:
 *   wr-cc -rtp acvm_vending_vxworks.c -static -o acvm.vxe
 *
 * Run with Python simulator (`sim_host.py`):
 *   [vxWorks *]# acvm.vxe 10.0.2.2
 */

#include <vxWorks.h>
#include <taskLib.h>
#include <semLib.h>
#include <msgQLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static SEM_ID semCoinEvent, semDeliver, semExcessRefund, semDispMutex;
static MSG_Q_ID qAmount, qDisplay;

static volatile int itemCost = 8;   /* default: Chocolate / Coffee = 8 */
static volatile int running  = 1;
static int sockFd = -1;

static void postDisplay(const char *msg)
{
    char buf[96];
    snprintf(buf, sizeof(buf), "%s", msg);
    msgQSend(qDisplay, buf, (UINT)strlen(buf) + 1, WAIT_FOREVER, MSG_PRI_NORMAL);
}

static int Task_Display(void)
{
    char msg[96];
    while (running)
    {
        if (msgQReceive(qDisplay, msg, sizeof(msg), 20) > 0)
        {
            semTake(semDispMutex, WAIT_FOREVER);
            printf("[LCD] %s\n", msg);
            if (sockFd >= 0)
            {
                char wire[112];
                snprintf(wire, sizeof(wire), "LCD %s\n", msg);
                send(sockFd, wire, strlen(wire), 0);
            }
            semGive(semDispMutex);
        }
    }
    return 0;
}

static int Task_Collect(void)
{
    int amt = 0;
    while (running)
    {
        if (msgQReceive(qAmount, (char *)&amt, sizeof(amt), 20) > 0)
        {
            if (amt >= itemCost)
            {
                postDisplay("WAIT: Preparing your order...");
                msgQSend(qAmount, (char *)&amt, sizeof(amt), WAIT_FOREVER, MSG_PRI_URGENT);
                semGive(semDeliver);
            }
            else
            {
                char msg[96];
                snprintf(msg, sizeof(msg), "INSERT MORE: %d inserted, need %d", amt, itemCost);
                postDisplay(msg);
            }
        }
    }
    return 0;
}

static int Task_Deliver(void)
{
    while (running)
    {
        if (semTake(semDeliver, 20) == OK)
        {
            taskDelay(30); /* simulate electromechanical dispensing */
            postDisplay("DISPENSED: Enjoy! Checking change...");
            semGive(semExcessRefund);
        }
    }
    return 0;
}

static int Task_ExcessRefund(void)
{
    int amt = 0;
    while (running)
    {
        if (semTake(semExcessRefund, 20) == OK)
        {
            if (msgQReceive(qAmount, (char *)&amt, sizeof(amt), 10) > 0)
            {
                int change = amt - itemCost;
                if (change > 0)
                {
                    char msg[96];
                    snprintf(msg, sizeof(msg), "REFUND: Please collect %d change", change);
                    postDisplay(msg);
                }
                else
                {
                    postDisplay("READY: Insert coins (1, 2, 5)");
                }
            }
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    int totalInserted = 0;
    char line[128];

    printf("=== Raj Kamal ACVM (Coffee/Chocolate Vending Machine) on VxWorks 7 ===\n");

    if (argc > 1)
    {
        struct sockaddr_in addr;
        sockFd = socket(AF_INET, SOCK_STREAM, 0);
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(5555);
        inet_pton(AF_INET, argv[1], &addr.sin_addr);
        if (connect(sockFd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
            printf("[ACVM] Connected to Python UI at %s:5555\n", argv[1]);
        else
        {
            printf("[ACVM] Could not connect to %s:5555, using console input\n", argv[1]);
            close(sockFd);
            sockFd = -1;
        }
    }

    semCoinEvent    = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    semDeliver      = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    semExcessRefund = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    semDispMutex    = semMCreate(SEM_Q_PRIORITY | SEM_INVERSION_SAFE);

    qAmount  = msgQCreate(8, sizeof(int), MSG_Q_FIFO);
    qDisplay = msgQCreate(16, 96, MSG_Q_FIFO);

    taskSpawn("tCollect", 108, 0, 8192, (FUNCPTR)Task_Collect,      0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tDeliver", 110, 0, 8192, (FUNCPTR)Task_Deliver,      0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tRefund",  112, 0, 8192, (FUNCPTR)Task_ExcessRefund, 0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tDisplay", 115, 0, 8192, (FUNCPTR)Task_Display,      0,0,0,0,0,0,0,0,0,0);

    postDisplay("WELCOME! Espresso=5, Latte=8, HotChoc=10. Insert coins!");

    while (running)
    {
        int n = 0;
        if (sockFd >= 0)
        {
            n = (int)recv(sockFd, line, sizeof(line) - 1, 0);
            if (n <= 0) break;
            line[n] = '\0';
        }
        else
        {
            printf("cmd (COIN 1|2|5, ITEM 5|8|10, QUIT): ");
            fflush(stdout);
            if (!fgets(line, sizeof(line), stdin)) break;
        }

        if (strncmp(line, "QUIT", 4) == 0)
        {
            running = 0;
        }
        else if (strncmp(line, "ITEM ", 5) == 0)
        {
            itemCost = atoi(line + 5);
            postDisplay("ITEM SELECTED. Insert coins!");
        }
        else if (strncmp(line, "COIN ", 5) == 0)
        {
            int c = atoi(line + 5);
            totalInserted += c;
            msgQSend(qAmount, (char *)&totalInserted, sizeof(totalInserted),
                     WAIT_FOREVER, MSG_PRI_NORMAL);
            if (totalInserted >= itemCost)
                totalInserted = 0; /* reset for next customer after dispense */
        }
    }

    if (sockFd >= 0) close(sockFd);
    printf("=== ACVM stopped ===\n");
    return 0;
}
