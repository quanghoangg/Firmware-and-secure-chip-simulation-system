#include "honhon_hal_edn.h"

#include "honhon_hal_csrng_command.h"
#include "honhon_hal_internal.h"
#include "hw/top/edn_regs.h"

HAL_StatusTypeDef HAL_EDN_Init(const EDN_HandleTypeDef *edn) {
  if (edn == NULL || edn->Instance == 0 || edn->GenerateBlocks == 0 ||
      edn->GenerateBlocks > kCsrngMaxGenerateBlocks || edn->RequestsBetweenReseeds == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(edn->Instance);
  const uint32_t current = mmio_region_read32(region, EDN_CTRL_REG_OFFSET);
  if (mmio_region_read32(region, EDN_REGWEN_REG_OFFSET) == 0 ||
      bitfield_field32_read(current, EDN_CTRL_EDN_ENABLE_FIELD) != kMultiBitBool4False) {
    return HAL_ERROR;
  }

  const uint32_t fifo_reset = bitfield_field32_write(
      EDN_CTRL_REG_RESVAL, EDN_CTRL_CMD_FIFO_RST_FIELD, kMultiBitBool4True);
  mmio_region_write32(region, EDN_CTRL_REG_OFFSET, fifo_reset);
  mmio_region_write32(region, EDN_CTRL_REG_OFFSET, EDN_CTRL_REG_RESVAL);
  mmio_region_write32(region, EDN_RESEED_CMD_REG_OFFSET,
                      csrng_command(kCsrngReseed, 0));
  mmio_region_write32(region, EDN_GENERATE_CMD_REG_OFFSET,
                      csrng_command(kCsrngGenerate, edn->GenerateBlocks));
  mmio_region_write32(region, EDN_MAX_NUM_REQS_BETWEEN_RESEEDS_REG_OFFSET,
                      edn->RequestsBetweenReseeds);
  uint32_t control = bitfield_field32_write(
      EDN_CTRL_REG_RESVAL, EDN_CTRL_AUTO_REQ_MODE_FIELD, kMultiBitBool4True);
  control = bitfield_field32_write(control, EDN_CTRL_EDN_ENABLE_FIELD, kMultiBitBool4True);
  mmio_region_write32(region, EDN_CTRL_REG_OFFSET, control);

  const uint32_t ready = (1u << EDN_SW_CMD_STS_CMD_RDY_BIT) |
                         (1u << EDN_SW_CMD_STS_CMD_REG_RDY_BIT);
  const HAL_StatusTypeDef status =
      hal_wait_bits(region, EDN_SW_CMD_STS_REG_OFFSET, ready, ready, 0);
  if (status != HAL_OK) {
    return status;
  }
  mmio_region_write32(region, EDN_SW_CMD_REQ_REG_OFFSET, csrng_command(kCsrngInstantiate, 0));
  const uint32_t ack = 1u << EDN_SW_CMD_STS_CMD_ACK_BIT;
  const uint32_t error = EDN_SW_CMD_STS_CMD_STS_MASK << EDN_SW_CMD_STS_CMD_STS_OFFSET;
  return hal_wait_bits(region, EDN_SW_CMD_STS_REG_OFFSET, ack, ack, error);
}
