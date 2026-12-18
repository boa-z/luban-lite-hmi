#ifndef HMI_EXECUTION_PORT_H
#define HMI_EXECUTION_PORT_H
#include "contracts/hmi_product.h"
#include "core/hmi_core.h"
#include "diagnostics/hmi_diagnostics.h"
/**
 * @brief 固件运行时：一个运行时线程独占 Core、协议适配器与 Product 回调，每条已打开的 CAN
 * 总线一个发送线程（驱动发送可能等待硬件）。UI 线程只经动作队列提交意图，并在状态锁内复制快照。
 */
typedef struct
{
    const hmi_product_t *product;
    hmi_core_t *core;
    bool (*runtime_init)(hmi_core_t *core);
    /** @brief 发布给 UI 的快照副本存储，不得与 Core 或 UI 自己的副本重叠。 */
    hmi_core_storage_t published_storage;
    /** @brief 公共诊断实例（MSH `hmi` 查询），由状态锁保护。 */
    hmi_diagnostics_t *public_diagnostics;
} hmi_execution_config_t;
/** @brief 初始化供 UI 快照与公共诊断共享的状态锁；主线程在绑定查询前调用，重复调用返回 true。 */
bool hmi_execution_state_init(void);
/** @brief 平台内取得/释放状态锁；仅线程上下文调用，锁内不做 UART 输出。 */
void hmi_execution_state_lock(void);
void hmi_execution_state_unlock(void);
/** @brief 主线程调用一次，建立队列并启动运行时线程。 */
bool hmi_execution_start(const hmi_execution_config_t *config);
/** @brief UI/MSH 提交本机设置动作；true 只表示已入队，结果以之后发布的快照为准。 */
bool hmi_execution_action(void *context, const hmi_action_t *action);
/**
 * @brief UI 线程在状态锁内复制最新快照；快照未变化时不重复复制。
 * @return false 表示运行时尚未发布第一份快照，此时不得渲染。
 */
bool hmi_execution_present(hmi_snapshot_t *snapshot, const hmi_core_storage_t *storage);
/** @brief UI 线程每轮成功呈现后调用，作为看门狗的 UI 心跳。 */
void hmi_execution_ui_heartbeat(void);
/** @brief 看门狗采样：运行时线程与 UI 线程的循环计数；运行时尚未启动时返回 false。 */
typedef struct
{
    uint32_t app_runs, ui_ticks;
    uint32_t actions_dropped; /* 运行期间未能入队的动作数，仅用于诊断。 */
    bool expect_ui;
} hmi_execution_liveness_t;
bool hmi_execution_liveness(hmi_execution_liveness_t *out);
#endif
