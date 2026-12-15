/* 模拟写入后计数器延迟更新、读取报错和持续不匹配，覆盖实际 RT-Thread 端口。 */
#define _POSIX_C_SOURCE 200809L
#define RT_USING_RTC
#define INIT_APP_EXPORT(fn)
#include "platform/rtthread/hmi_rtc_port.c"
#include <assert.h>

static unsigned writes, reads, delay_us, stale_reads, read_errors;
static time_t target;
static int offset;
static bool reject_write;

rt_device_t rt_device_find(const char *name)
{
    static struct rt_device device;
    assert(strcmp(name, "rtc") == 0);
    return &device;
}

void rt_hw_us_delay(rt_uint32_t us)
{
    delay_us += us;
}

rt_err_t set_timestamp(time_t timestamp)
{
    ++writes;
    target = timestamp;
    reads = delay_us = 0u;
    return reject_write ? -RT_ERROR : RT_EOK;
}

rt_err_t get_timestamp(time_t *timestamp)
{
    ++reads;
    if (reads <= read_errors)
        return -RT_ERROR;
    *timestamp = reads <= stale_reads ? target - 3600 : target + offset;
    return RT_EOK;
}

int main(void)
{
    /* 北京时间 2051-02-14 08:00:00，对应界面动作 31917。 */
    const hmi_wall_time_t utc = {2051, 2, 14, 0, 0, 0, true};
    assert(hmi_rtc_port_init() == RT_EOK);
    assert(hmi_wall_clock_write(&utc));
    assert(writes == 1u && reads == 1u && delay_us == 0u);

    stale_reads = 3u;
    assert(hmi_wall_clock_write(&utc));
    assert(writes == 2u && reads == 4u && delay_us == 300u);
    stale_reads = 0u;
    read_errors = 10u;
    offset = 1;
    assert(hmi_wall_clock_write(&utc));
    assert(writes == 3u && reads == 11u && delay_us == 1000u);

    read_errors = 11u;
    assert(!hmi_wall_clock_write(&utc));
    assert(writes == 4u && reads == 11u && delay_us == 1000u);
    read_errors = 0u;
    offset = 2;
    assert(!hmi_wall_clock_write(&utc));
    assert(writes == 5u && reads == 11u && delay_us == 1000u);
    reject_write = true;
    assert(!hmi_wall_clock_write(&utc));
    assert(writes == 6u && reads == 0u && delay_us == 0u);
    return 0;
}
