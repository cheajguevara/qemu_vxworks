/*
 * Raj Kamal - Embedded Systems (2nd Ed), Chapter 9, Examples 9.21 - 9.25
 * VxWorks 7 RTP adaptation:
 *   - Binary Semaphore  (semBCreate / semGive / semTake)
 *   - Mutex Semaphore   (semMCreate with SEM_Q_PRIORITY | SEM_INVERSION_SAFE)
 *   - Counting Semaphore(semCCreate)
 *   - Message Queue     (msgQCreate / msgQSend / msgQReceive)
 *   - Task Spawning     (taskSpawn)
 *
 * Build (in WSL after `source sdkenv.sh`):
 *   wr-cc -rtp ex9_21_to_9_25_rtos_basics.c -static -o ex9_basics.vxe
 */

#include <vxWorks.h>
#include <taskLib.h>
#include <semLib.h>
#include <msgQLib.h>
#include <stdio.h>
#include <string.h>

#define MAX_MSGS      10
#define MAX_MSG_LEN   64
#define COUNT_LIMIT   5

static SEM_ID   semBCharIntrFlagID;   /* Ex 9.21: Binary event semaphore */
static SEM_ID   semMReadPortAKey;     /* Ex 9.22: Priority-safe mutex    */
static SEM_ID   semCCountID;          /* Ex 9.23: Counting semaphore     */
static MSG_Q_ID portAInputID;         /* Ex 9.24/9.25: Message queue     */

static char sharedBuffer[128];
static volatile int done = 0;

/* Simulates an ISR / producer feeding bytes into Port A (Ex 9.21 + 9.23 + 9.24) */
static int taskReadPortA(void)
{
    const char *samples[] = { "HELLO", "VXWORKS", "QEMU", "RTOS", "DONE" };
    int i;

    for (i = 0; i < 5; i++)
    {
        taskDelay(30); /* simulate waiting for port A interrupt */

        /* Ex 9.22 / 9.23: Lock shared resource with mutex */
        semTake(semMReadPortAKey, WAIT_FOREVER);
        snprintf(sharedBuffer, sizeof(sharedBuffer), "PORT_A:%s", samples[i]);
        semGive(semMReadPortAKey);

        /* Ex 9.21: Signal binary event flag */
        semGive(semBCharIntrFlagID);

        /* Ex 9.23: Increment counting semaphore */
        semGive(semCCountID);

        /* Ex 9.24: Send message to queue */
        msgQSend(portAInputID, (char *)samples[i], (UINT)strlen(samples[i]) + 1,
                 WAIT_FOREVER, MSG_PRI_NORMAL);

        printf("[ReadPortA] Produced item %d: %s\n", i + 1, samples[i]);
    }
    return 0;
}

/* Consumer task (Ex 9.21 + 9.22 + 9.23 + 9.25) */
static int taskMessagePortA(void)
{
    char msg[MAX_MSG_LEN];
    int count = 0;

    while (count < COUNT_LIMIT)
    {
        /* Ex 9.21: Wait for binary semaphore */
        semTake(semBCharIntrFlagID, WAIT_FOREVER);

        /* Ex 9.23: Consume one token from counting semaphore */
        semTake(semCCountID, WAIT_FOREVER);

        /* Ex 9.22: Safely read shared buffer */
        semTake(semMReadPortAKey, WAIT_FOREVER);
        printf("[MsgPortA]  SharedBuffer = '%s'\n", sharedBuffer);
        semGive(semMReadPortAKey);

        /* Ex 9.25: Receive from message queue */
        if (msgQReceive(portAInputID, msg, sizeof(msg), WAIT_FOREVER) != ERROR)
        {
            printf("[MsgPortA]  Dequeued msg = '%s'\n", msg);
        }
        count++;
    }

    done = 1;
    return 0;
}

int main(void)
{
    TASK_ID tidRead, tidMsg;

    printf("=== Raj Kamal Ch.9 (Examples 9.21 - 9.25) on VxWorks 7 ===\n");

    semBCharIntrFlagID = semBCreate(SEM_Q_PRIORITY, SEM_EMPTY);
    semMReadPortAKey   = semMCreate(SEM_Q_PRIORITY | SEM_INVERSION_SAFE | SEM_DELETE_SAFE);
    semCCountID        = semCCreate(SEM_Q_FIFO, 0);
    portAInputID       = msgQCreate(MAX_MSGS, MAX_MSG_LEN, MSG_Q_FIFO);

    if (!semBCharIntrFlagID || !semMReadPortAKey || !semCCountID || !portAInputID)
    {
        printf("Error creating IPC objects!\n");
        return -1;
    }

    tidMsg  = taskSpawn("tMsgPortA",  110, 0, 8192, (FUNCPTR)taskMessagePortA,
                        0,0,0,0,0,0,0,0,0,0);
    tidRead = taskSpawn("tReadPortA", 105, 0, 8192, (FUNCPTR)taskReadPortA,
                        0,0,0,0,0,0,0,0,0,0);

    if (tidMsg == TASK_ID_ERROR || tidRead == TASK_ID_ERROR)
    {
        printf("Error spawning tasks!\n");
        return -1;
    }

    while (!done)
    {
        taskDelay(10);
    }

    semDelete(semBCharIntrFlagID);
    semDelete(semMReadPortAKey);
    semDelete(semCCountID);
    msgQDelete(portAInputID);

    printf("=== Completed Examples 9.21 - 9.25 ===\n");
    return 0;
}
