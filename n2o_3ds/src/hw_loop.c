#include "hw_loop.h"

#include <3ds.h>
#include <string.h>

#define STUB_PATH "/3ds/netload_stub.3dsx"      /* for SetTarget: relative to the SD card */
#define STUB_ARG "sdmc:" STUB_PATH

/* hb:ldr takes the program's path (command 2), then its arguments (command 3): a count, then the
 * strings. Both are needed, or the next program parses stale arguments. */
static Result send_buffer(Handle loader, u16 command, const void* data, u32 size, u32 buffer_id)
{
    u32* cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(command, 0, 2);
    cmd[1] = IPC_Desc_StaticBuffer(size, buffer_id);
    cmd[2] = (u32)data;
    const Result sent = svcSendSyncRequest(loader);
    return R_FAILED(sent) ? sent : (Result)cmd[1];
}

void n2o_hw_return_to_stub(void)
{
    static struct { u32 count; char text[0x3FC]; } arguments;
    Handle loader;
    if (R_FAILED(svcConnectToPort(&loader, "hb:ldr")))
        return;
    arguments.count = 1;
    memcpy(arguments.text, STUB_ARG, sizeof STUB_ARG);
    if (R_SUCCEEDED(send_buffer(loader, 2, STUB_PATH, sizeof STUB_PATH, 0)))
        send_buffer(loader, 3, &arguments, sizeof arguments, 1);
    svcCloseHandle(loader);
}
