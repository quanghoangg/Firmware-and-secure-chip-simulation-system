#include "honhon_hal_entropy_src.h"

#include "honhon_hal_internal.h"
#include "hw/top/entropy_src_regs.h"
#include "sw/device/lib/base/multibits.h"

HAL_StatusTypeDef HAL_ENTROPY_SRC_Init(const ENTROPY_SRC_HandleTypeDef *entropy) {
  if (entropy == NULL || entropy->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(entropy->Instance);
  if (mmio_region_read32(region, ENTROPY_SRC_REGWEN_REG_OFFSET) == 0 ||
      mmio_region_read32(region, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET) !=
          ENTROPY_SRC_MODULE_ENABLE_REG_RESVAL) {
    return HAL_ERROR;
  }

  // Use conditioning while keeping the FIPS flags at their reset values.
  uint32_t config = bitfield_field32_write(
      ENTROPY_SRC_CONF_REG_RESVAL, ENTROPY_SRC_CONF_FIPS_ENABLE_FIELD, kMultiBitBool4True);
  uint32_t control = ENTROPY_SRC_ENTROPY_CONTROL_REG_RESVAL;
  if (entropy->RouteToSoftware) {
    config = bitfield_field32_write(config, ENTROPY_SRC_CONF_ENTROPY_DATA_REG_ENABLE_FIELD,
                                     kMultiBitBool4True);
    control = bitfield_field32_write(control, ENTROPY_SRC_ENTROPY_CONTROL_ES_ROUTE_FIELD,
                                      kMultiBitBool4True);
  }
  mmio_region_write32(region, ENTROPY_SRC_ENTROPY_CONTROL_REG_OFFSET, control);
  mmio_region_write32(region, ENTROPY_SRC_CONF_REG_OFFSET, config);
  mmio_region_write32(region, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET, kMultiBitBool4True);
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ENTROPY_SRC_ReadSeed(
    const ENTROPY_SRC_HandleTypeDef *entropy, uint32_t seed[HAL_ENTROPY_SRC_SEED_WORDS]) {
  if (entropy == NULL || entropy->Instance == 0 || !entropy->RouteToSoftware ||
      seed == NULL) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(entropy->Instance);
  const uint32_t valid = 1u << ENTROPY_SRC_INTR_STATE_ES_ENTROPY_VALID_BIT;
  const uint32_t errors = (1u << ENTROPY_SRC_INTR_STATE_ES_HEALTH_TEST_FAILED_BIT) |
                          (1u << ENTROPY_SRC_INTR_STATE_ES_FATAL_ERR_BIT);
  HAL_StatusTypeDef status =
      hal_wait_bits(region, ENTROPY_SRC_INTR_STATE_REG_OFFSET, valid, valid, errors);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < HAL_ENTROPY_SRC_SEED_WORDS; ++i) {
    seed[i] = mmio_region_read32(region, ENTROPY_SRC_ENTROPY_DATA_REG_OFFSET);
  }
  mmio_region_write32(region, ENTROPY_SRC_INTR_STATE_REG_OFFSET, valid);
  return HAL_OK;
}
