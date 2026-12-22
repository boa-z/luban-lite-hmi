#include "platform/common/hmi_diag_commands.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define U(x) ((unsigned long)(x))
static void line(hmi_diag_line_fn emit, void *ctx, const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    emit(ctx, buffer);
}
bool hmi_diag_query(int argc, const char *const *argv, hmi_diag_query_t *q)
{
    if (!q || !argv || argc < 2 || argc > 3 || !argv[0] || strcmp(argv[0], "hmi") || !argv[1])
        return false;
    static const char *const names[] = {"info", "diag", "can", "signal"};
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (!strcmp(argv[1], names[i]))
        {
            *q = (hmi_diag_query_t){.kind = (hmi_diag_query_kind_t)i, .bus = -1};
            if (argc == 2)
                return q->kind != HMI_QUERY_SIGNAL;
            if (!argv[2])
                return false;
            if (q->kind == HMI_QUERY_SIGNAL)
            {
                q->key = argv[2];
                return *q->key != 0;
            }
            if (q->kind == HMI_QUERY_CAN && (!strcmp(argv[2], "0") || !strcmp(argv[2], "1")))
            {
                q->bus = argv[2][0] - '0';
                return true;
            }
            return false;
        }
    return false;
}
static void runtime(const hmi_diag_snapshot_t *s, hmi_diag_line_fn emit, void *ctx)
{
    const hmi_diag_runtime_t *d = &s->runtime;
    if (!d->available)
    {
        emit(ctx, "runtime unavailable");
        return;
    }
    line(emit, ctx, "runtime connected=%u generation=%lu adapters=%lu", d->connected, U(d->generation),
         U(d->adapters));
    line(emit, ctx, "runtime accepted=%lu dispatched=%lu malformed=%lu unrouted=%lu decode_failed=%lu",
         U(d->counters.accepted), U(d->counters.dispatched), U(d->counters.malformed),
         U(d->counters.unrouted), U(d->counters.decode_failed));
}
static void can(const hmi_diag_snapshot_t *s, unsigned bus, hmi_diag_line_fn emit, void *ctx)
{
    const hmi_diag_can_t *d = &s->can[bus];
    if (!d->available)
    {
        line(emit, ctx, "can%u unavailable", bus);
        return;
    }
    if (d->board_available)
        line(emit, ctx, "can%u open=%u bitrate=%lu", bus, d->open, U(d->bitrate));
    else
        line(emit, ctx, "can%u open=unavailable bitrate=unavailable", bus);
    line(emit, ctx, "can%u rx=%lu tx=%lu drop=%lu rx_error=%lu tx_error=%lu", bus, U(d->rx),
         U(d->tx), U(d->rx_drop), U(d->rx_error), U(d->tx_error));
    if (d->board_available)
    {
        line(emit, ctx, "can%u state=%lu drv_rx=%lu drv_tx=%lu drv_tx_drop=%lu drv_tx_err=%lu", bus,
             U(d->state), U(d->drv_rx_pkg), U(d->drv_tx_pkg), U(d->drv_tx_drop), U(d->drv_tx_err));
        line(emit, ctx, "can%u err ack=%lu bit=%lu fmt=%lu stuff=%lu crc=%lu", bus, U(d->err_ack),
             U(d->err_bit), U(d->err_format), U(d->err_stuff), U(d->err_crc));
        line(emit, ctx, "can%u hw mode=%02lx stat=%02lx tec=%lu rec=%lu errcode=%02lx", bus, U(d->hw_mode),
             U(d->hw_stat), U(d->tec), U(d->rec), U(d->hw_errcode));
    }
    if (d->rx_seen)
        line(emit, ctx, "can%u last_rx_age_ms=%lu", bus, U(s->uptime_ms - d->last_rx_ms));
    else
        line(emit, ctx, "can%u last_rx_age_ms=unavailable", bus);
    if (d->tx_seen)
        line(emit, ctx, "can%u last_tx_age_ms=%lu", bus, U(s->uptime_ms - d->last_tx_ms));
    else
        line(emit, ctx, "can%u last_tx_age_ms=unavailable", bus);
}
void hmi_diag_render(const hmi_diag_query_t *q, const hmi_diag_view_t *v, hmi_diag_line_fn emit, void *ctx)
{
    if (!q || !v || !v->snapshot || !emit)
        return;
    const hmi_diag_snapshot_t *s = v->snapshot;
    switch (q->kind)
    {
    case HMI_QUERY_INFO:
    {
        const hmi_build_info_t *b = v->build;
        if (!b)
        {
            emit(ctx, "build identity unavailable");
            break;
        }
#define FIELD(k, f) line(emit, ctx, k " : %s", b->f ? b->f : "unavailable")
        FIELD("product", product);
        FIELD("platform", platform_revision);
        FIELD("sdk", sdk_revision);
        FIELD("lvgl", lvgl_version);
        FIELD("board", board);
        FIELD("build_date", build_date);
        FIELD("build_time", build_time);
        FIELD("display_version", display_version);
#undef FIELD
        line(emit, ctx, "uptime_ms : %lu", U(s->uptime_ms));
        break;
    }
    case HMI_QUERY_DIAG:
        runtime(s, emit, ctx);
        for (unsigned i = 0; i < HMI_BUS_COUNT; ++i)
            can(s, i, emit, ctx);
        break;
    case HMI_QUERY_CAN:
        for (unsigned i = 0; i < HMI_BUS_COUNT; ++i)
            if (q->bus < 0 || (unsigned)q->bus == i)
                can(s, i, emit, ctx);
        break;
    case HMI_QUERY_SIGNAL:
    {
        const hmi_diag_signal_t *d = v->signal;
        if (!d)
        {
            line(emit, ctx, "signal not found: %s", q->key);
            break;
        }
        static const char *const states[] = {"UNKNOWN", "VALID", "STALE", "ERROR"};
        line(emit, ctx, "signal id=%u key=%s value=%.9g unit=%s", d->id, d->key, (double)d->value.value,
             d->unit ? d->unit : "");
        line(emit, ctx, "state=%s source=%u timestamp_ms=%lu age_ms=%lu stale_ms=%lu",
             d->value.state < 4 ? states[d->value.state] : "UNKNOWN", d->value.source,
             U(d->value.timestamp_ms), U(d->age_ms), U(d->stale_ms));
        break;
    }
    }
}
