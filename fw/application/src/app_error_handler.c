#include "app_error.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "app_util_platform.h"
#include "nrf_strerror.h"

#if defined(SOFTDEVICE_PRESENT) && SOFTDEVICE_PRESENT
#include "nrf_sdm.h"
#endif

#include "mui_core.h"
#include "nrf_delay.h"
#include "cache.h"

/*lint -save -e14 */
void app_error_fault_handler(uint32_t id, uint32_t pc, uint32_t info)
{
    __disable_irq();
    NRF_LOG_FINAL_FLUSH();

#ifndef DEBUG
    NRF_LOG_ERROR("Fatal error");
#else
    char error[256] = {0};

    switch (id)
    {
#if defined(SOFTDEVICE_PRESENT) && SOFTDEVICE_PRESENT
        case NRF_FAULT_ID_SD_ASSERT:
            snprintf(error, sizeof(error), "SD ASSERT at 0x%08x", (unsigned int)pc);
            break;
        case NRF_FAULT_ID_APP_MEMACC:
            snprintf(error, sizeof(error), "SD MEMACC at 0x%08x", (unsigned int)pc);
            break;
#endif
        case NRF_FAULT_ID_SDK_ASSERT:
        {
            assert_info_t * p_info = (assert_info_t *)info;
            snprintf(error, sizeof(error), "ASSERT %s:%u",
                     p_info->p_file_name,
                     p_info->line_num);
            break;
        }
        case NRF_FAULT_ID_SDK_ERROR:
        {
            error_info_t * p_info = (error_info_t *)info;
            snprintf(error, sizeof(error), "ERR %u [%s]\n%s:%u",
                     p_info->err_code,
                     nrf_strerror_get(p_info->err_code),
                     p_info->p_file_name,
                     p_info->line_num);
            break;
        }
        default:
            snprintf(error, sizeof(error), "UNKNOWN FAULT 0x%08x", (unsigned int)pc);
            break;
    }

    NRF_LOG_ERROR("%s", error);
    mui_panic(mui(), error);
    cache_clean();
    nrf_delay_ms(3000);
#endif

    NRF_LOG_WARNING("System reset");
    NVIC_SystemReset();
}

void HardFault_Handler(void)
{
    uint32_t *sp = (uint32_t *) __get_MSP();
    uint32_t ia = sp[12];

    printf("Hard Fault at address: 0x%08x\r\n", (unsigned int)ia);

#ifdef DEBUG
    char error[64];
    snprintf(error, sizeof(error), "HARD FAULT\nPC: 0x%08x", (unsigned int)ia);
    mui_panic(mui(), error);
    nrf_delay_ms(3000);
#endif

    cache_clean();
    NRF_LOG_WARNING("System reset");
    NVIC_SystemReset();
}

void _exit(int status)
{
    NRF_LOG_WARNING("System reset: %d", status);
    cache_clean();
    NVIC_SystemReset();
}
