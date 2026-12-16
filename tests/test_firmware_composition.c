#include "contracts/hmi_firmware.h"
#include "contracts/hmi_product.h"
#include "core/hmi_core.h"
#include "core/hmi_snapshot.h"
#include "ui/common/i18n/hmi_i18n_runtime.h"
#include <assert.h>
#include <lvgl.h>
int main(void)
{
    hmi_firmware_composition_t composition;
    assert(!hmi_firmware_compose(NULL));
    assert(hmi_firmware_compose(&composition));
    const hmi_product_t *product = hmi_product_get();
    assert(product && product->ui);
    const hmi_core_storage_t stores[] = {composition.domain, composition.presentation, composition.ui};
    hmi_core_t cores[3];
    for (size_t i = 0u; i < 3u; ++i)
    {
        assert(hmi_core_init(&cores[i], product->catalog, &stores[i]));
        for (size_t j = 0u; j < i; ++j)
        {
            assert(!stores[i].signals || stores[i].signals != stores[j].signals);
            assert(!stores[i].parameters || stores[i].parameters != stores[j].parameters);
            assert(!stores[i].faults || stores[i].faults != stores[j].faults);
        }
    }
    assert(product->catalog->signal_count > 0u);
    cores[0].snapshot.signals[0].value = 17.0f;
    hmi_snapshot_t copy;
    for (size_t i = 1u; i < 3u; ++i)
    {
        assert(hmi_snapshot_copy(&copy, &stores[i], &cores[0].snapshot) == HMI_SNAPSHOT_COPIED);
        assert(copy.signals[0].value == 17.0f);
    }
    cores[0].snapshot.signals[0].value = 19.0f;
    assert(copy.signals[0].value == 17.0f);
    lv_init();
    assert(hmi_i18n_init());
    assert(HMI_LANGUAGE_ZH == 0 && HMI_LANGUAGE_EN == 1);
    assert(hmi_i18n_selected_language() == HMI_LANGUAGE_ZH);
    static const hmi_i18n_language_t languages[] = {
        {HMI_LANGUAGE_ZH, "zh", NULL, NULL},
        {HMI_LANGUAGE_EN, "en", NULL, NULL},
        {HMI_LANGUAGE_FIRST_EXTENSION, "fr", NULL, NULL}};
    assert(hmi_i18n_register_languages(languages, 3u));
    hmi_language_t id = HMI_LANGUAGE_EN;
    assert(hmi_i18n_language_id("zh-CN", &id) && id == HMI_LANGUAGE_ZH);
    assert(hmi_i18n_language_id("fr", &id) && id == HMI_LANGUAGE_FIRST_EXTENSION);
    assert(!hmi_i18n_language_id("unknown", &id) && id == HMI_LANGUAGE_FIRST_EXTENSION);
    assert(hmi_i18n_set_language(id));
    assert(hmi_i18n_register_languages(languages, 1u));
    assert(hmi_i18n_selected_language() == HMI_LANGUAGE_ZH);
    assert(!hmi_i18n_set_language(HMI_LANGUAGE_EN));
    assert(hmi_i18n_init() && (!composition.locale_init || composition.locale_init()));
    lv_deinit();
    return 0;
}
