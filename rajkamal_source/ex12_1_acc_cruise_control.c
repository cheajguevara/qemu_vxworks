/*
 * Raj Kamal - Embedded Systems (2nd Ed), Chapter 12, Example 12.1
 * Adaptive Cruise Control (ACC) System in VxWorks 7 (RTP)
 *
 * 5 Tasks (Table 12.3):
 *   - task_Alignment  (prio 101)
 *   - task_ReadRange  (prio 103)
 *   - task_Speed      (prio 105)
 *   - task_Range_Rate (prio 107)
 *   - task_Algorithm  (prio 109)
 *
 * Optional Python Host Bridge:
 *   Pass host IP (e.g. `ex12_acc.vxe 10.0.2.2`) to stream live telemetry
 *   to `sim_host.py` and receive simulated front-car distance / speed updates!
 *
 * Build:
 *   wr-cc -rtp ex12_1_acc_cruise_control.c -static -o ex12_acc.vxe
 */

#include <vxWorks.h>
#include <taskLib.h>
#include <semLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static SEM_ID sigAlign, sigRange, sigSpeed, sigACC, sigReset;

static volatile int simFrontDistM  = 120; /* meters to front car   */
static volatile int simCurrentKmh  = 80;  /* our car speed (km/h)  */
static volatile int cruiseSpeedKmh = 90;  /* target cruise (km/h)  */
static volatile int safeRangeM     = 75;  /* safe distance (m)     */
static volatile int running        = 1;

static int rangeErrorM = 0;
static int speedErrorKmh = 0;
static int throttleCmd = 0;
static int emergencyBrake = 0;
static int sockFd = -1;

static int task_Alignment(void)
{
    int step = 0;
    while (running)
    {
        if (semTake(sigReset, 20) == OK)
        {
            step = (step + 1) % 4;
            semGive(sigAlign);
        }
    }
    return 0;
}

static int task_ReadRange(void)
{
    while (running)
    {
        if (semTake(sigAlign, 20) == OK)
        {
            /* In hardware: Port_Ranging pulse delay * 1.5e8 m/s */
            semGive(sigRange);
        }
    }
    return 0;
}

static int task_Speed(void)
{
    while (running)
    {
        if (semTake(sigRange, 20) == OK)
        {
            /* In hardware: wheel counter deltaT */
            semGive(sigSpeed);
        }
    }
    return 0;
}

static int task_Range_Rate(void)
{
    while (running)
    {
        if (semTake(sigSpeed, 20) == OK)
        {
            rangeErrorM   = simFrontDistM - safeRangeM;
            speedErrorKmh = cruiseSpeedKmh - simCurrentKmh;
            semGive(sigACC);
        }
    }
    return 0;
}

static int task_Algorithm(void)
{
    while (running)
    {
        if (semTake(sigACC, 20) == OK)
        {
            if (simFrontDistM < 35)
            {
                emergencyBrake = 1;
                throttleCmd = -100;
                if (simCurrentKmh > 0) simCurrentKmh -= 10;
            }
            else if (rangeErrorM < 0)
            {
                emergencyBrake = 0;
                throttleCmd = -30;
                if (simCurrentKmh > 20) simCurrentKmh -= 4;
            }
            else
            {
                emergencyBrake = 0;
                throttleCmd = (speedErrorKmh > 0) ? 25 : (speedErrorKmh < 0 ? -15 : 0);
                simCurrentKmh += (throttleCmd > 0) ? 2 : (throttleCmd < 0 ? -2 : 0);
            }

            printf("[ACC] dist=%3dm (safe=%dm) | speed=%3dkm/h (target=%dkm/h) | throttle=%+4d%% | brake=%s\n",
                   simFrontDistM, safeRangeM, simCurrentKmh, cruiseSpeedKmh,
                   throttleCmd, emergencyBrake ? "EMERGENCY!" : "off");

            if (sockFd >= 0)
            {
                char out[160], in[128];
                int n;
                snprintf(out, sizeof(out),
                         "ACC dist=%d safe=%d speed=%d target=%d throttle=%d brake=%d\n",
                         simFrontDistM, safeRangeM, simCurrentKmh, cruiseSpeedKmh,
                         throttleCmd, emergencyBrake);
                send(sockFd, out, strlen(out), 0);

                n = (int)recv(sockFd, in, sizeof(in) - 1, MSG_DONTWAIT);
                if (n > 0)
                {
                    int d, t;
                    in[n] = '\0';
                    if (sscanf(in, "DIST %d", &d) == 1) simFrontDistM = d;
                    if (sscanf(in, "TARGET %d", &t) == 1) cruiseSpeedKmh = t;
                    if (strncmp(in, "QUIT", 4) == 0) running = 0;
                }
            }

            taskDelay(30);
            semGive(sigReset);
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    int cycles = 0;

    printf("=== Raj Kamal Ch.12 (Example 12.1) Adaptive Cruise Control on VxWorks 7 ===\n");

    if (argc > 1)
    {
        struct sockaddr_in addr;
        sockFd = socket(AF_INET, SOCK_STREAM, 0);
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(5555);
        inet_pton(AF_INET, argv[1], &addr.sin_addr);
        if (connect(sockFd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
        {
            printf("[ACC] Connected to Python host simulator at %s:5555\n", argv[1]);
        }
        else
        {
            printf("[ACC] Could not connect to %s:5555, running standalone\n", argv[1]);
            close(sockFd);
            sockFd = -1;
        }
    }

    sigAlign = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    sigRange = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    sigSpeed = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    sigACC   = semBCreate(SEM_Q_FIFO, SEM_EMPTY);
    sigReset = semBCreate(SEM_Q_FIFO, SEM_FULL);

    taskSpawn("tAlign",   101, 0, 8192, (FUNCPTR)task_Alignment,  0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tRange",   103, 0, 8192, (FUNCPTR)task_ReadRange,  0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tSpeed",   105, 0, 8192, (FUNCPTR)task_Speed,      0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tRngRate", 107, 0, 8192, (FUNCPTR)task_Range_Rate, 0,0,0,0,0,0,0,0,0,0);
    taskSpawn("tAlgo",    109, 0, 8192, (FUNCPTR)task_Algorithm,  0,0,0,0,0,0,0,0,0,0);

    while (running)
    {
        taskDelay(30);
        if (sockFd < 0)
        {
            /* Standalone demo scenario: front car slows down then speeds up */
            cycles++;
            if (cycles == 4)  simFrontDistM = 60;
            if (cycles == 7)  simFrontDistM = 30;
            if (cycles == 10) simFrontDistM = 110;
            if (cycles >= 14) running = 0;
        }
    }

    if (sockFd >= 0) close(sockFd);
    printf("=== ACC stopped ===\n");
    return 0;
}
