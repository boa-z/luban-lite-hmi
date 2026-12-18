#include "platform/rtthread/debug/hmi_debug_console.h"
#include "platform/common/hmi_diag_commands.h"
#include "platform/rtthread/hmi_board_port.h"
#include "platform/rtthread/hmi_execution_port.h"
#include <finsh.h>
#include <rtthread.h>
static struct rt_mutex console_mutex;
static hmi_diagnostics_t *diagnostics;
static const hmi_build_info_t *identity;
/* 查询副本不占 MSH 小栈；console mutex 保护并发的命令调用。 */
static hmi_diag_snapshot_t snapshot;
static hmi_diag_signal_t signal;
bool hmi_debug_init(hmi_diagnostics_t *diag, const hmi_build_info_t *build)
{
    if (!diag || !build || diagnostics)
        return false;
    if (rt_mutex_init(&console_mutex, "hmi.query", RT_IPC_FLAG_PRIO) != RT_EOK)
        return false;
    identity = build;
    diagnostics = diag;
    return true;
}
static void output(void *ctx, const char *line)
{
    (void)ctx;
    /* 这是 MSH 展示端；业务路径和锁内不调用 Console。 */
    rt_kprintf("%s\n", line);
}
static int hmi(int argc, char **argv)
{
    hmi_diag_query_t query;
    if (!hmi_diag_query(argc, (const char *const *)argv, &query))
    {
        output(NULL, "usage: hmi info|diag|can [0|1]|signal <key>");
        return -RT_EINVAL;
    }
    if (!diagnostics)
    {
        output(NULL, "hmi diagnostics not initialized");
        return -RT_ERROR;
    }
    rt_mutex_take(&console_mutex, RT_WAITING_FOREVER);
    hmi_diag_view_t view = {.snapshot = &snapshot, .build = identity};
    hmi_execution_state_lock();
    uint32_t now = (uint32_t)hmi_board_now_ms();
    hmi_diagnostics_snapshot(diagnostics, now, &snapshot);
    if (query.kind == HMI_QUERY_SIGNAL && hmi_diagnostics_signal(diagnostics, query.key, now, &signal))
        view.signal = &signal;
    hmi_execution_state_unlock();
    hmi_diag_render(&query, &view, output, NULL);
    rt_mutex_release(&console_mutex);
    return RT_EOK;
}
MSH_CMD_EXPORT(hmi, HMI diagnostics queries);
