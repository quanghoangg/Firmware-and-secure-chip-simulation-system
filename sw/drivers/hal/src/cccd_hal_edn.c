#include "cccd_hal_edn.h"

#include "cccd_hal_csrng_command.h"
#include "cccd_hal_internal.h"

HAL_StatusTypeDef HAL_EDN_Init(const EDN_HandleTypeDef *edn) {
  if (edn == NULL || edn->Instance == 0 || edn->GenerateBlocks == 0 ||
      edn->GenerateBlocks > kCsrngMaxGenerateBlocks || edn->RequestsBetweenReseeds == 0) {
    return HAL_ERROR;
  }
  EDN_TypeDef *const regs = (EDN_TypeDef *)edn->Instance;
  const uint32_t current = regs->CTRL;
  if (regs->REGWEN == 0u ||
      CCCD_FIELD_GET(current, EDN_CTRL_EDN_ENABLE_MASK, EDN_CTRL_EDN_ENABLE_SHIFT) !=
          CCCD_MUBI4_FALSE) {
    return HAL_ERROR;
  }

  const uint32_t fifo_reset = CCCD_FIELD_SET(EDN_CTRL_RESVAL, EDN_CTRL_CMD_FIFO_RST_MASK,
                                             EDN_CTRL_CMD_FIFO_RST_SHIFT, CCCD_MUBI4_TRUE);
  regs->CTRL = fifo_reset;
  regs->CTRL = EDN_CTRL_RESVAL;
  regs->RESEED_CMD = csrng_command(kCsrngReseed, 0);
  regs->GENERATE_CMD = csrng_command(kCsrngGenerate, edn->GenerateBlocks);
  regs->MAX_NUM_REQS_BETWEEN_RESEEDS = edn->RequestsBetweenReseeds;

  uint32_t control = CCCD_FIELD_SET(EDN_CTRL_RESVAL, EDN_CTRL_AUTO_REQ_MODE_MASK,
                                    EDN_CTRL_AUTO_REQ_MODE_SHIFT, CCCD_MUBI4_TRUE);
  control = CCCD_FIELD_SET(control, EDN_CTRL_EDN_ENABLE_MASK,
                           EDN_CTRL_EDN_ENABLE_SHIFT, CCCD_MUBI4_TRUE);
  regs->CTRL = control;

  const uint32_t ready = CCCD_BIT(EDN_SW_CMD_STS_CMD_RDY_BIT) |
                         CCCD_BIT(EDN_SW_CMD_STS_CMD_REG_RDY_BIT);
  const HAL_StatusTypeDef status = hal_wait_bits(&regs->SW_CMD_STS, ready, ready, 0u);
  if (status != HAL_OK) {
    return status;
  }
  regs->SW_CMD_REQ = csrng_command(kCsrngInstantiate, 0);
  const uint32_t ack = CCCD_BIT(EDN_SW_CMD_STS_CMD_ACK_BIT);
  const uint32_t error = EDN_SW_CMD_STS_CMD_STS_MASK << EDN_SW_CMD_STS_CMD_STS_SHIFT;
  return hal_wait_bits(&regs->SW_CMD_STS, ack, ack, error);
}
