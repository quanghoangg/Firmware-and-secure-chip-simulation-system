#include "cccd_hal_csrng.h"

#include "cccd_hal_csrng_command.h"
#include "cccd_hal_internal.h"

HAL_StatusTypeDef HAL_CSRNG_Init(const CSRNG_HandleTypeDef *csrng) {
  if (csrng == NULL || csrng->Instance == 0) {
    return HAL_ERROR;
  }
  CSRNG_TypeDef *const regs = (CSRNG_TypeDef *)csrng->Instance;
  if (regs->REGWEN == 0u) {
    return HAL_ERROR;
  }
  uint32_t control = CCCD_FIELD_SET(CSRNG_CTRL_RESVAL, CSRNG_CTRL_ENABLE_MASK,
                                    CSRNG_CTRL_ENABLE_SHIFT, CCCD_MUBI4_TRUE);
  if (csrng->EnableSoftwareApp) {
    control = CCCD_FIELD_SET(control, CSRNG_CTRL_SW_APP_ENABLE_MASK,
                             CSRNG_CTRL_SW_APP_ENABLE_SHIFT, CCCD_MUBI4_TRUE);
  }
  regs->CTRL = control;
  return HAL_OK;
}

static bool csrng_software_app(const CSRNG_HandleTypeDef *csrng) {
  return csrng != NULL && csrng->Instance != 0 && csrng->EnableSoftwareApp;
}

static HAL_StatusTypeDef csrng_submit(CSRNG_TypeDef *regs, uint32_t command) {
  const uint32_t ready = CCCD_BIT(CSRNG_SW_CMD_STS_CMD_RDY_BIT);
  HAL_StatusTypeDef status = hal_wait_bits(&regs->SW_CMD_STS, ready, ready, 0u);
  if (status == HAL_OK) {
    regs->CMD_REQ = command;
  }
  return status;
}

static HAL_StatusTypeDef csrng_complete(const CSRNG_TypeDef *regs) {
  const uint32_t ack = CCCD_BIT(CSRNG_SW_CMD_STS_CMD_ACK_BIT);
  const uint32_t error = CSRNG_SW_CMD_STS_CMD_STS_MASK << CSRNG_SW_CMD_STS_CMD_STS_SHIFT;
  return hal_wait_bits(&regs->SW_CMD_STS, ack, ack, error);
}

static HAL_StatusTypeDef csrng_run(const CSRNG_HandleTypeDef *csrng, uint32_t operation) {
  if (!csrng_software_app(csrng)) {
    return HAL_ERROR;
  }
  CSRNG_TypeDef *const regs = (CSRNG_TypeDef *)csrng->Instance;
  const HAL_StatusTypeDef status = csrng_submit(regs, csrng_command(operation, 0));
  return status == HAL_OK ? csrng_complete(regs) : status;
}

HAL_StatusTypeDef HAL_CSRNG_Instantiate(const CSRNG_HandleTypeDef *csrng) {
  return csrng_run(csrng, kCsrngInstantiate);
}

HAL_StatusTypeDef HAL_CSRNG_Reseed(const CSRNG_HandleTypeDef *csrng) {
  return csrng_run(csrng, kCsrngReseed);
}

HAL_StatusTypeDef HAL_CSRNG_Uninstantiate(const CSRNG_HandleTypeDef *csrng) {
  return csrng_run(csrng, kCsrngUninstantiate);
}

HAL_StatusTypeDef HAL_CSRNG_Generate(const CSRNG_HandleTypeDef *csrng,
                                     uint32_t *words, size_t word_count) {
  const size_t blocks = word_count / HAL_CSRNG_BLOCK_WORDS;
  if (!csrng_software_app(csrng) || words == NULL || blocks == 0 ||
      blocks > kCsrngMaxGenerateBlocks || word_count % HAL_CSRNG_BLOCK_WORDS != 0) {
    return HAL_ERROR;
  }

  CSRNG_TypeDef *const regs = (CSRNG_TypeDef *)csrng->Instance;
  HAL_StatusTypeDef status = csrng_submit(regs, csrng_command(kCsrngGenerate, (uint32_t)blocks));
  if (status != HAL_OK) {
    return status;
  }
  // Drain each block as it arrives. The command can remain busy until it is drained.
  for (size_t offset = 0; offset < word_count; offset += HAL_CSRNG_BLOCK_WORDS) {
    bool output_ready = false;
    for (unsigned i = 0; i < kHalPollLimit; ++i) {
      const uint32_t command_status = regs->SW_CMD_STS;
      if ((command_status & CCCD_BIT(CSRNG_SW_CMD_STS_CMD_ACK_BIT)) != 0u &&
          CCCD_FIELD_GET(command_status, CSRNG_SW_CMD_STS_CMD_STS_MASK,
                         CSRNG_SW_CMD_STS_CMD_STS_SHIFT) !=
              CSRNG_SW_CMD_STS_CMD_STS_SUCCESS) {
        return HAL_ERROR;
      }
      if ((regs->GENBITS_VLD & CCCD_BIT(CSRNG_GENBITS_VLD_GENBITS_VLD_BIT)) != 0u) {
        output_ready = true;
        break;
      }
    }
    if (!output_ready) {
      return HAL_TIMEOUT;
    }
    for (size_t i = 0; i < HAL_CSRNG_BLOCK_WORDS; ++i) {
      words[offset + i] = regs->GENBITS;
    }
  }
  return csrng_complete(regs);
}
