#include "honhon_hal_csrng.h"

#include "honhon_hal_csrng_command.h"
#include "honhon_hal_internal.h"
#include "hw/top/csrng_regs.h"

HAL_StatusTypeDef HAL_CSRNG_Init(const CSRNG_HandleTypeDef *csrng) {
  if (csrng == NULL || csrng->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(csrng->Instance);
  if (mmio_region_read32(region, CSRNG_REGWEN_REG_OFFSET) == 0) {
    return HAL_ERROR;
  }
  uint32_t control = bitfield_field32_write(
      CSRNG_CTRL_REG_RESVAL, CSRNG_CTRL_ENABLE_FIELD, kMultiBitBool4True);
  if (csrng->EnableSoftwareApp) {
    control = bitfield_field32_write(control, CSRNG_CTRL_SW_APP_ENABLE_FIELD,
                                     kMultiBitBool4True);
  }
  mmio_region_write32(region, CSRNG_CTRL_REG_OFFSET, control);
  return HAL_OK;
}

static bool csrng_software_app(const CSRNG_HandleTypeDef *csrng) {
  return csrng != NULL && csrng->Instance != 0 && csrng->EnableSoftwareApp;
}

static HAL_StatusTypeDef csrng_submit(mmio_region_t region, uint32_t command) {
  const uint32_t ready = 1u << CSRNG_SW_CMD_STS_CMD_RDY_BIT;
  HAL_StatusTypeDef status =
      hal_wait_bits(region, CSRNG_SW_CMD_STS_REG_OFFSET, ready, ready, 0);
  if (status == HAL_OK) {
    mmio_region_write32(region, CSRNG_CMD_REQ_REG_OFFSET, command);
  }
  return status;
}

static HAL_StatusTypeDef csrng_complete(mmio_region_t region) {
  const uint32_t ack = 1u << CSRNG_SW_CMD_STS_CMD_ACK_BIT;
  const uint32_t error = CSRNG_SW_CMD_STS_CMD_STS_MASK << CSRNG_SW_CMD_STS_CMD_STS_OFFSET;
  return hal_wait_bits(region, CSRNG_SW_CMD_STS_REG_OFFSET, ack, ack, error);
}

static HAL_StatusTypeDef csrng_run(const CSRNG_HandleTypeDef *csrng, uint32_t operation) {
  if (!csrng_software_app(csrng)) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(csrng->Instance);
  const HAL_StatusTypeDef status = csrng_submit(region, csrng_command(operation, 0));
  return status == HAL_OK ? csrng_complete(region) : status;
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

  const mmio_region_t region = mmio_region_from_addr(csrng->Instance);
  HAL_StatusTypeDef status = csrng_submit(region, csrng_command(kCsrngGenerate, blocks));
  if (status != HAL_OK) {
    return status;
  }
  // Drain each block as it arrives. The command can remain busy until it is drained.
  for (size_t offset = 0; offset < word_count; offset += HAL_CSRNG_BLOCK_WORDS) {
    bool output_ready = false;
    for (unsigned i = 0; i < kHalPollLimit; ++i) {
      const uint32_t command_status = mmio_region_read32(region, CSRNG_SW_CMD_STS_REG_OFFSET);
      if (bitfield_bit32_read(command_status, CSRNG_SW_CMD_STS_CMD_ACK_BIT) &&
          bitfield_field32_read(command_status, CSRNG_SW_CMD_STS_CMD_STS_FIELD) !=
              CSRNG_SW_CMD_STS_CMD_STS_VALUE_SUCCESS) {
        return HAL_ERROR;
      }
      if (mmio_region_read32(region, CSRNG_GENBITS_VLD_REG_OFFSET) &
          (1u << CSRNG_GENBITS_VLD_GENBITS_VLD_BIT)) {
        output_ready = true;
        break;
      }
    }
    if (!output_ready) {
      return HAL_TIMEOUT;
    }
    for (size_t i = 0; i < HAL_CSRNG_BLOCK_WORDS; ++i) {
      words[offset + i] = mmio_region_read32(region, CSRNG_GENBITS_REG_OFFSET);
    }
  }
  return csrng_complete(region);
}
