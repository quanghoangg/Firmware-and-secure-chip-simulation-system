#include "cccd_hal_entropy_src.h"

#include "cccd_hal_internal.h"

HAL_StatusTypeDef HAL_ENTROPY_SRC_Init(const ENTROPY_SRC_HandleTypeDef *entropy) {
  if (entropy == NULL || entropy->Instance == 0) {
    return HAL_ERROR;
  }
  ENTROPY_SRC_TypeDef *const regs = (ENTROPY_SRC_TypeDef *)entropy->Instance;
  if (regs->REGWEN == 0u || regs->MODULE_ENABLE != ENTROPY_SRC_MODULE_ENABLE_RESVAL) {
    return HAL_ERROR;
  }

  // Use conditioning while keeping the FIPS flags at their reset values.
  uint32_t config = CCCD_FIELD_SET(ENTROPY_SRC_CONF_RESVAL,
                                   ENTROPY_SRC_CONF_FIPS_ENABLE_MASK,
                                   ENTROPY_SRC_CONF_FIPS_ENABLE_SHIFT, CCCD_MUBI4_TRUE);
  uint32_t control = ENTROPY_SRC_ENTROPY_CONTROL_RESVAL;
  if (entropy->RouteToSoftware) {
    config = CCCD_FIELD_SET(config, ENTROPY_SRC_CONF_ENTROPY_DATA_REG_ENABLE_MASK,
                            ENTROPY_SRC_CONF_ENTROPY_DATA_REG_ENABLE_SHIFT, CCCD_MUBI4_TRUE);
    control = CCCD_FIELD_SET(control, ENTROPY_SRC_ENTROPY_CONTROL_ES_ROUTE_MASK,
                             ENTROPY_SRC_ENTROPY_CONTROL_ES_ROUTE_SHIFT, CCCD_MUBI4_TRUE);
  }
  regs->ENTROPY_CONTROL = control;
  regs->CONF = config;
  regs->MODULE_ENABLE = CCCD_MUBI4_TRUE;
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ENTROPY_SRC_ReadSeed(
    const ENTROPY_SRC_HandleTypeDef *entropy, uint32_t seed[HAL_ENTROPY_SRC_SEED_WORDS]) {
  if (entropy == NULL || entropy->Instance == 0 || !entropy->RouteToSoftware ||
      seed == NULL) {
    return HAL_ERROR;
  }
  ENTROPY_SRC_TypeDef *const regs = (ENTROPY_SRC_TypeDef *)entropy->Instance;
  const uint32_t valid = CCCD_BIT(ENTROPY_SRC_INTR_ES_ENTROPY_VALID_BIT);
  const uint32_t errors = CCCD_BIT(ENTROPY_SRC_INTR_ES_HEALTH_TEST_FAILED_BIT) |
                          CCCD_BIT(ENTROPY_SRC_INTR_ES_FATAL_ERR_BIT);
  HAL_StatusTypeDef status = hal_wait_bits(&regs->INTR_STATE, valid, valid, errors);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < HAL_ENTROPY_SRC_SEED_WORDS; ++i) {
    seed[i] = regs->ENTROPY_DATA;
  }
  regs->INTR_STATE = valid;
  return HAL_OK;
}
