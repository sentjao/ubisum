#include "platform/TrustPartition.h"
#include "nvs_flash.h"

namespace ubisum {

esp_err_t TrustPartition::mount()
{
    return nvs_flash_init_partition(kPartition);
}

} // namespace ubisum
