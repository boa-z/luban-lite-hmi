#define LOG_TAG "hmi.rtc"
#define LOG_LVL LOG_LVL_INFO
#include "platform/rtthread/hmi_rtc_port.h"
#include "contracts/hmi_wall_clock.h"
#include <drivers/rtc.h>
#include <rthw.h>
#include <rtthread.h>
#include <time.h>
#include <ulog.h>

/* UI 与运行时都可能读取时钟。直接取 RTC 秒数，避免写后读到旧缓存。 */
static bool rtc_read_utc(hmi_wall_time_t *out, void *context)
{
    (void)context;
    time_t raw;
    if (get_timestamp(&raw) != RT_EOK || (int64_t)raw <= HMI_RTC_FLOOR_UTC)
        return false;
    struct tm utc;
    /* gmtime_r 只做纯日历换算，不读时区；本端口固定输出 UTC，区域平移由使用方负责。 */
    if (!gmtime_r(&raw, &utc))
        return false;
    out->year = (uint16_t)(utc.tm_year + 1900);
    out->month = (uint8_t)(utc.tm_mon + 1);
    out->day = (uint8_t)(utc.tm_mday);
    out->hour = (uint8_t)(utc.tm_hour);
    out->minute = (uint8_t)(utc.tm_min);
    out->second = (uint8_t)(utc.tm_sec);
    out->valid = true;
    return true;
}

bool hmi_rtc_port_available(void)
{
    return rt_device_find("rtc") != RT_NULL;
}

/* D13x 的计数器从 2020 年起算，驱动使用 time_t 传递 Unix 秒数。
 * 按工具链实际位宽检查转换，允许 64 位 time_t 跨过 2038 年。 */
static bool rtc_write_utc(const hmi_wall_time_t *utc, void *context)
{
    (void)context;
    int64_t seconds;
    if (!hmi_wall_time_to_epoch(utc, &seconds) || seconds <= HMI_RTC_FLOOR_UTC ||
        (int64_t)(time_t)seconds != seconds)
        return false;
    rt_err_t rc = set_timestamp((time_t)seconds);
    if (rc != RT_EOK)
    {
        LOG_E("RTC write failed rc=%d target=%lu", (int)rc, (unsigned long)seconds);
        return false;
    }

    /* HAL 写入 TIME 后触发 INIT，回读来自另一个寄存器 TCNT。首次读到旧值时只重读，
     * 避免重复写入重置计时。正常路径立即返回，异常路径累计延时最多 1 ms。 */
    enum
    {
        READBACK_RETRIES = 10u, /* 首次读取之外的复读次数。 */
        READBACK_GAP_US = 100u  /* 两次读取之间的等待时间，微秒。 */
    };
    time_t actual = 0;
    for (unsigned attempt = 0; attempt <= READBACK_RETRIES; ++attempt)
    {
        if (attempt != 0u)
            rt_hw_us_delay(READBACK_GAP_US);
        rc = get_timestamp(&actual);
        /* 恰好跨秒时，下一秒也是有效回读。 */
        if (rc == RT_EOK && ((int64_t)actual == seconds || (int64_t)actual == seconds + 1))
            return true;
    }
    if (rc != RT_EOK)
        LOG_E("RTC readback failed rc=%d target=%lu", (int)rc, (unsigned long)seconds);
    else
        LOG_E("RTC readback mismatch target=%lu actual=%lu", (unsigned long)seconds, (unsigned long)actual);
    return false;
}

int hmi_rtc_port_init(void)
{
#ifdef RT_USING_RTC
    hmi_wall_clock_bind(rtc_read_utc, RT_NULL);
    hmi_wall_clock_bind_set(rtc_write_utc, RT_NULL);
    if (!hmi_rtc_port_available())
    {
        /* 驱动没注册时 time() 仍可能返回 -1，这里只记录一次，避免界面误以为时钟有效。 */
        LOG_E("event=rtc source=system result=device_missing");
        return RT_EOK;
    }
    hmi_wall_time_t now;
    if (hmi_wall_clock_read(&now))
        LOG_I("event=rtc source=system result=ready UTC %04u-%02u-%02u %02u:%02u:%02u", now.year, now.month,
              now.day, now.hour, now.minute, now.second);
    else
        LOG_W("event=rtc source=system result=invalid_utc");
#else
    /* 未启用 RTC 的构建保持未绑定状态，读取一律返回 false，界面显示占位符。 */
    LOG_W("RT_USING_RTC is off; wall clock stays unavailable");
#endif
    return RT_EOK;
}
INIT_APP_EXPORT(hmi_rtc_port_init);
