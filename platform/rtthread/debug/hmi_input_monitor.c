/* SPDX-License-Identifier: Apache-2.0 */
#define LOG_TAG "hmi.input"
#define LOG_LVL LOG_LVL_INFO
#include "platform/rtthread/debug/hmi_debug_console.h"
#include "platform/rtthread/hmi_execution_port.h"
#include <aic_core.h>
#include <aic_drv_irq.h>
#include <aic_hal_gpio.h>
#include <rtdevice.h>
#include <rtthread.h>
#include <ulog.h>
#if defined(RT_USING_FINSH) && !defined(RT_USING_POSIX_STDIO) && !defined(FINSH_POLL_MODE)
#include <shell.h>
#endif

/* D13x 中断入口维护的计数，与 SDK list_irq 同源。UART0 包含所有中断原因。 */
extern uint32_t g_irqcnt[];
static struct rt_thread worker;
static rt_ubase_t stack[2048u / sizeof(rt_ubase_t)];
static const hmi_diagnostics_t *published;
static rt_base_t touch_pin;

typedef struct
{
    uint32_t at_ms, app_runs, ui_ticks, actions_dropped;
    hmi_diag_touch_t touch;
    uint32_t touch_irq, uart_irq;
    int irq_enabled;          /* touch 线程读屏时会暂时屏蔽中断，-1 表示无法读取。 */
    int rx_put, rx_get;       /* UART0 软件环形缓冲区写、读位置，-1 表示不可用。 */
    bool rx_full;
    int touch_thread, shell_thread, log_thread; /* RT_THREAD_* 状态，-1 表示未找到。 */
} input_sample_t;

/* 串口完全无输出时，调试器可直接查看最近一次采样。只驻留 RAM。 */
static volatile input_sample_t input_latest;

static int thread_state(char *name)
{
    rt_enter_critical();
    rt_thread_t thread = rt_thread_find(name);
    int state = thread ? (int)(thread->stat & RT_THREAD_STAT_MASK) : -1;
    rt_exit_critical();
    return state;
}

static void sample_uart(input_sample_t *sample)
{
    sample->uart_irq = g_irqcnt[UART0_IRQn];
    sample->rx_put = sample->rx_get = -1;
#if defined(RT_USING_SERIAL_V1) && defined(RT_USING_CONSOLE)
    /* 只读中断接收队列的索引，避免取走 FinSH 的输入或替换接收回调。 */
    rt_device_t device = rt_console_get_device();
    if (!device || rt_strncmp(device->parent.name, "uart0", RT_NAME_MAX) != 0)
        return;
    const rt_base_t level = rt_hw_interrupt_disable();
    if (device->open_flag & RT_DEVICE_FLAG_INT_RX)
    {
        const struct rt_serial_rx_fifo *fifo = ((rt_serial_t *)device)->serial_rx;
        if (fifo)
        {
            sample->rx_put = fifo->put_index;
            sample->rx_get = fifo->get_index;
            sample->rx_full = fifo->is_full;
        }
    }
    rt_hw_interrupt_enable(level);
#endif
}

static int touch_irq_enabled(void)
{
    unsigned mask;
    if (touch_pin < 0 || touch_pin >= GPIO_MAX_PIN ||
        hal_gpio_group_get_irq_en(GPIO_GROUP(touch_pin), &mask) != 0)
        return -1;
    return (mask >> GPIO_GROUP_PIN(touch_pin)) & 1u;
}

/* SDK 的 touch 和 tshell 都会无限等待接收信号量。只有原线程仍在等这一个
 * 信号量时才补发通知，读屏、重开中断和取串口数据仍由各自的线程完成。 */
static bool wake_input_waiter(const input_sample_t *sample, bool touch)
{
    bool sent = false;
    rt_enter_critical();
    rt_thread_t thread = rt_thread_find(touch ? "touch" : "tshell");
    rt_sem_t sem = (rt_sem_t)rt_object_find(touch ? "touch_sem" : "shrx", RT_Object_Class_Semaphore);
    rt_device_t dev = rt_device_find(touch ? AIC_TOUCH_PANEL_NAME : "uart0");
    if (thread && sem && dev && (dev->open_flag & RT_DEVICE_OFLAG_OPEN) && dev->rx_indicate)
    {
        /* 采样后原线程可能已处理完数据。锁住调度重查设备，最后与 ISR 互斥检查等待队列。 */
        bool pending = false;
        if (touch)
            pending = touch_irq_enabled() == 0 && g_irqcnt[AIC_GPIO_TO_IRQ(touch_pin)] == sample->touch_irq;
#if defined(RT_USING_FINSH) && !defined(RT_USING_POSIX_STDIO) && !defined(FINSH_POLL_MODE)
        else if (sem->parent.suspend_thread.next == &thread->tlist &&
                 rt_strcmp(finsh_get_device(), "uart0") == 0)
        {
            input_sample_t current = {0};
            sample_uart(&current);
            pending = current.rx_get == sample->rx_get && (current.rx_full || current.rx_put != current.rx_get);
        }
#endif
        const rt_base_t level = rt_hw_interrupt_disable();
        if (pending && sem->parent.suspend_thread.next == &thread->tlist &&
            sem->parent.suspend_thread.prev == &thread->tlist && sem->value == 0)
            sent = rt_sem_release(sem) == RT_EOK;
        rt_hw_interrupt_enable(level);
    }
    rt_exit_critical();
    return sent;
}

static void sample_input(void)
{
    static input_sample_t previous = {.irq_enabled = -1};
    static uint32_t last_report;
    static bool stalled, touch_notified, shell_notified;
    hmi_execution_liveness_t live;
    if (!hmi_execution_liveness(&live))
        return;
    input_sample_t s = {.at_ms = rt_tick_get_millisecond(), .app_runs = live.app_runs,
                        .ui_ticks = live.ui_ticks, .actions_dropped = live.actions_dropped, .irq_enabled = -1};
    hmi_debug_lock();
    s.touch = published->data.touch;
    hmi_debug_unlock();
    s.irq_enabled = touch_irq_enabled();
    if (s.irq_enabled >= 0)
        s.touch_irq = g_irqcnt[AIC_GPIO_TO_IRQ(touch_pin)];
    sample_uart(&s);
    s.touch_thread = thread_state("touch");
    s.shell_thread = thread_state("tshell");
    s.log_thread = thread_state("ulog_async");
    input_latest = s;

    /* 只比较相邻采样。空闲、长按和正常等待信号量都允许无限持续。 */
    const bool masked = s.irq_enabled == 0 && previous.irq_enabled == 0 && s.touch_irq == previous.touch_irq;
    const bool pending = (s.rx_full || s.rx_put != s.rx_get) && s.rx_get == previous.rx_get &&
                         (previous.rx_full || previous.rx_put != previous.rx_get);
    /* 同一段停滞只补一次。正常读屏期间 touch 等待 I2C，不能提前打开中断。 */
    const bool wake_touch = masked && !touch_notified && wake_input_waiter(&s, true);
    const bool wake_shell = pending && !shell_notified && wake_input_waiter(&s, false);
    touch_notified = masked && (touch_notified || wake_touch);
    shell_notified = pending && (shell_notified || wake_shell);
    /* 两路都处理完再输出，避免串口异常拖住另一条输入路径。 */
    if (wake_touch || wake_shell)
        LOG_W("input wake sent: touch=%d shell=%d", wake_touch, wake_shell);
    const bool no_read = s.touch.available && s.touch.reads == previous.touch.reads;
    const bool suspect = previous.touch.available && (masked || pending || no_read);
    if (s.actions_dropped != previous.actions_dropped)
        LOG_W("action queue dropped=%u total=%u", s.actions_dropped - previous.actions_dropped,
              s.actions_dropped);
    if (suspect != stalled || !last_report || s.at_ms - last_report >= 30000u)
    {
        if (suspect && !stalled)
            LOG_W("sample unchanged: masked=%d rx_pending=%d no_lv_read=%d", masked, pending, no_read);
        else if (stalled && !suspect)
            LOG_I("input sample progressing again");
        LOG_I("app=%u ui=%u tp_irq=%u en=%d read=%u", s.app_runs, s.ui_ticks, s.touch_irq, s.irq_enabled,
              s.touch.reads);
        LOG_I("press=%u release=%u click=%u state=%d", s.touch.presses, s.touch.releases, s.touch.clicks,
              (int)s.touch.state);
        LOG_I("uart_irq=%u put=%d get=%d full=%d touch=%d sh=%d log=%d", s.uart_irq, s.rx_put, s.rx_get,
              s.rx_full, s.touch_thread, s.shell_thread, s.log_thread);
        last_report = s.at_ms;
    }
    stalled = suspect;
    previous = s;
}

static void monitor_entry(void *arg)
{
    (void)arg;
    uint32_t last_sample = rt_tick_get_millisecond();
    for (;;)
    {
        const uint32_t now = rt_tick_get_millisecond();
        if (now - last_sample >= 1000u)
        {
            sample_input();
            last_sample = now;
        }
        hmi_debug_log_drain();
        rt_thread_mdelay(20);
    }
}

bool hmi_input_monitor_start(const hmi_diagnostics_t *diagnostics)
{
    published = diagnostics;
    touch_pin = rt_pin_get(AIC_TOUCH_PANEL_INT_PIN);
    /* 优先级低于触摸和看门狗。先复制诊断数据，解锁后才输出日志。 */
    if (rt_thread_init(&worker, "hmi_log", monitor_entry, RT_NULL, stack, sizeof(stack),
                       RT_THREAD_PRIORITY_MAX - 4, 5) != RT_EOK || rt_thread_startup(&worker) != RT_EOK)
    {
        LOG_W("input monitor unavailable");
        return false;
    }
    return true;
}
