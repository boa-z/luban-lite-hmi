#ifndef HMI_DIAGNOSTICS_H
#define HMI_DIAGNOSTICS_H
#include "contracts/hmi_can_frame.h"
#include "contracts/hmi_domain.h"
/** @brief 协议运行时计数：收到（accepted）后要么分发成功、要么未路由或解码失败。 */
typedef struct
{
    uint32_t accepted, malformed, unrouted, decode_failed, dispatched;
} hmi_runtime_diagnostics_t;
/** @brief Runtime 对外状态，无私有指针。 */
typedef struct
{
    bool available, connected;
    uint32_t generation;
    size_t adapters;
    hmi_runtime_diagnostics_t counters;
} hmi_diag_runtime_t;
/** @brief 总线统计；available 表示已接入观测，board_available 表示硬件状态已知。 */
typedef struct
{
    bool available, board_available, open, rx_seen, tx_seen;
    uint32_t bitrate, rx, tx, rx_drop, rx_error, tx_error, last_rx_ms, last_tx_ms;
    /** @brief 以下字段由板级 CAN 驱动只读采样；非硬件端口保持零值。 */
    uint32_t state; /**< 控制器状态：0 active、1 warning、2 passive、4 bus-off。 */
    uint32_t drv_rx_pkg, drv_tx_pkg, drv_tx_drop, drv_tx_err;
    uint32_t err_ack, err_bit, err_format, err_stuff, err_crc;
    uint32_t hw_mode, hw_stat, tec, rec, hw_errcode;
} hmi_diag_can_t;
/** @brief 一次统一查询结果；未接入的总线保持 available 为 false。 */
typedef struct
{
    uint32_t uptime_ms;
    hmi_diag_runtime_t runtime;
    hmi_diag_can_t can[HMI_BUS_COUNT];
} hmi_diag_snapshot_t;
/** @brief 构建身份字符串由构建系统提供，生命周期覆盖程序运行期。 */
typedef struct
{
    const char *product, *platform_revision, *sdk_revision, *lvgl_version, *board, *build_date, *build_time,
        *display_version;
} hmi_build_info_t;
/** @brief 调用者持有的静态诊断实例；data 由 owner 更新，跨线程由宿主锁保护。 */
typedef struct hmi_diagnostics
{
    hmi_diag_snapshot_t data;
    /** @brief 已发布的 Domain 快照，供 signal 查询读取；不归诊断实例所有。 */
    const hmi_snapshot_t *domain;
} hmi_diagnostics_t;
/** @brief 查询信号的值拷贝；key/unit 指向生命周期覆盖查询的只读产品目录。 */
typedef struct
{
    uint16_t id;
    const char *key, *unit;
    hmi_value_t value;
    uint32_t age_ms, stale_ms;
} hmi_diag_signal_t;
/** @brief 初始化实例，不分配、不阻塞；不得覆盖仍被模块绑定的实例。 */
void hmi_diagnostics_init(hmi_diagnostics_t *diag);
/** @brief 拷贝一致的状态；调用者必须与全部写者串行化，函数不持内部 OS 锁。 */
bool hmi_diagnostics_snapshot(const hmi_diagnostics_t *diag, uint32_t now, hmi_diag_snapshot_t *out);
/** @brief 按 canonical key 查询 Domain 公共快照，未找到返回 false；无控制副作用。 */
bool hmi_diagnostics_signal(const hmi_diagnostics_t *diag, const char *key, uint32_t now,
                            hmi_diag_signal_t *out);
/** @brief 饱和递增，长期运行不回绕；只由所属 owner 调用。 */
static inline void hmi_diag_increment(uint32_t *counter)
{
    if (*counter < UINT32_MAX)
        ++*counter;
}
/** @brief CAN 观测类型：接收成功、接收丢弃与接收错误。 */
typedef enum
{
    HMI_CAN_RX,
    HMI_CAN_RX_DROP,
    HMI_CAN_RX_ERROR
} hmi_diag_can_event_t;
/** @brief 在驱动/队列边界记录总线统计。 */
void hmi_diagnostics_can(hmi_diagnostics_t *diag, hmi_bus_role_t bus, hmi_diag_can_event_t event,
                         uint32_t now);
#endif
