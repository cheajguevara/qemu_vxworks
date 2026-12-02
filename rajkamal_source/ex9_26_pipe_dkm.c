/*
 * Raj Kamal - Embedded Systems (2nd Ed), Chapter 9, Example 9.26
 * Named Pipes in VxWorks (pipeDrv, pipeDevCreate, open, write, read, select)
 *
 * NOTE: pipeDrv() and pipeDevCreate() are KERNEL-SPACE APIs, so this example
 * must be built as a DKM (.out) and loaded in the VxWorks kernel shell (`->`).
 *
 * Usage in VxWorks kernel shell:
 *   -> ld < ex9_26_pipe_dkm.out
 *   -> ex9_26_run
 */

#include <vxWorks.h>
#include <pipeDrv.h>
#include <ioLib.h>
#include <selectLib.h>
#include <taskLib.h>
#include <stdio.h>
#include <string.h>

#define PIPE_NAME "/pipe/pipeUserInfo"

int ex9_26_run(void)
{
    int fd;
    char info[32] = "RajKamal-Vx7";
    char buf[32];
    fd_set readFds;
    int numRead;

    pipeDrv();

    if (pipeDevCreate(PIPE_NAME, 4, 32) == ERROR)
    {
        printf("pipeDevCreate failed (maybe already exists)\n");
    }

    fd = open(PIPE_NAME, O_RDWR, 0);
    if (fd == ERROR)
    {
        printf("open(%s) failed\n", PIPE_NAME);
        return ERROR;
    }

    write(fd, info, (int)strlen(info) + 1);
    printf("[Pipe] Wrote: '%s'\n", info);

    FD_ZERO(&readFds);
    FD_SET(fd, &readFds);

    if (select(fd + 1, &readFds, NULL, NULL, NULL) > 0 && FD_ISSET(fd, &readFds))
    {
        numRead = read(fd, buf, sizeof(buf));
        printf("[Pipe] Read (%d bytes): '%s'\n", numRead, buf);
    }

    close(fd);
    return OK;
}
