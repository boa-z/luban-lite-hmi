#include "core/hmi_snapshot.h"
#include <stdint.h>
#include <string.h>

/* 地址区间只用于拒绝别名；不从整数构造或解引用指针。 */
typedef struct
{
    uintptr_t start;
    size_t size;
} memory_span_t;

static bool span_make(memory_span_t *span, const void *pointer, size_t count, size_t element)
{
    if ((count > SIZE_MAX / element) || ((count != 0u) && (pointer == NULL)))
    {
        return false;
    }
    span->start = (uintptr_t)pointer;
    span->size = count * element;
    return span->size <= UINTPTR_MAX - span->start;
}

static bool overlap(memory_span_t first, memory_span_t second)
{
    return (first.size != 0u) && (second.size != 0u) &&
           (first.start < second.start + second.size) && (second.start < first.start + first.size);
}

hmi_snapshot_result_t hmi_snapshot_copy(hmi_snapshot_t *destination,
                                           const hmi_core_storage_t *storage,
                                           const hmi_snapshot_t *source)
{
    if ((destination == NULL) || (storage == NULL) || (source == NULL) || (source->catalog == NULL))
    {
        return HMI_SNAPSHOT_INVALID;
    }
    const hmi_catalog_t *catalog = source->catalog;
    if ((storage->signal_capacity < catalog->signal_count) ||
        (storage->parameter_capacity < catalog->parameter_count))
    {
        return HMI_SNAPSHOT_CAPACITY;
    }
    memory_span_t writes[3];
    memory_span_t reads[7];
    if (!span_make(&writes[0], destination, 1u, sizeof(*destination)) ||
        !span_make(&writes[1], storage->signals, catalog->signal_count, sizeof(*storage->signals)) ||
        !span_make(&writes[2], storage->parameters, catalog->parameter_count, sizeof(*storage->parameters)) ||
        !span_make(&reads[0], source, 1u, sizeof(*source)) ||
        !span_make(&reads[1], source->signals, catalog->signal_count, sizeof(*source->signals)) ||
        !span_make(&reads[2], source->parameters, catalog->parameter_count, sizeof(*source->parameters)) ||
        !span_make(&reads[3], storage, 1u, sizeof(*storage)) ||
        !span_make(&reads[4], catalog, 1u, sizeof(*catalog)) ||
        !span_make(&reads[5], catalog->signals, catalog->signal_count, sizeof(*catalog->signals)) ||
        !span_make(&reads[6], catalog->parameters, catalog->parameter_count, sizeof(*catalog->parameters)))
    {
        return HMI_SNAPSHOT_INVALID;
    }
    for (size_t i = 0u; i < 3u; ++i)
    {
        for (size_t j = 0u; j < sizeof(reads) / sizeof(reads[0]); ++j)
        {
            if (overlap(writes[i], reads[j]))
            {
                return HMI_SNAPSHOT_ALIAS;
            }
        }
        for (size_t j = 0u; j < i; ++j)
        {
            if (overlap(writes[i], writes[j]))
            {
                return HMI_SNAPSHOT_ALIAS;
            }
        }
    }
    if (catalog->signal_count != 0u)
    {
        memcpy(storage->signals, source->signals, writes[1].size);
    }
    if (catalog->parameter_count != 0u)
    {
        memcpy(storage->parameters, source->parameters, writes[2].size);
    }
    hmi_snapshot_t copy = *source;
    copy.signals = storage->signals;
    copy.parameters = storage->parameters;
    *destination = copy;
    return HMI_SNAPSHOT_COPIED;
}
