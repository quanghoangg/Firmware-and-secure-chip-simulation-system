#include "boot_rng.h"

#include "boot_util.h"
#include "cccd.h"

enum {
  kRngPollLimit       = 200000u,
  kCsrngInstantiate   = 1u,
  kCsrngGenerate      = 3u,
  kCsrngUninstantiate = 5u,
};

static uint32_t csrng_command(uint32_t op, uint32_t generate_blocks) {
  return (generate_blocks << 12) | (CCCD_MUBI4_FALSE << 8) | op;
}

static bool csrng_submit(uint32_t command) {
  if (!boot_wait_bits(&CSRNG->SW_CMD_STS, CSRNG_SW_CMD_STS_CMD_RDY,
                      CSRNG_SW_CMD_STS_CMD_RDY, 0u, kRngPollLimit)) {
    return false;
  }
  CSRNG->CMD_REQ = command;
  return true;
}

static bool csrng_complete(void) {
  const uint32_t error = CSRNG_SW_CMD_STS_CMD_STS_MASK << CSRNG_SW_CMD_STS_CMD_STS_POS;
  return boot_wait_bits(&CSRNG->SW_CMD_STS, CSRNG_SW_CMD_STS_CMD_ACK,
                        CSRNG_SW_CMD_STS_CMD_ACK, error, kRngPollLimit);
}

static bool csrng_wait_genbits(void) {
  for (uint32_t i = 0; i < kRngPollLimit; ++i) {
    const uint32_t cmd_sts = CSRNG->SW_CMD_STS;
    if ((cmd_sts & CSRNG_SW_CMD_STS_CMD_ACK) != 0u &&
        CCCD_FIELD_GET(cmd_sts, CSRNG_SW_CMD_STS_CMD_STS_MASK,
                       CSRNG_SW_CMD_STS_CMD_STS_POS) != CSRNG_SW_CMD_STS_CMD_STS_SUCCESS) {
      return false;
    }
    if ((CSRNG->GENBITS_VLD & CSRNG_GENBITS_VLD_GENBITS_VLD) != 0u) {
      return true;
    }
  }
  return false;
}

bool boot_rng_generate_words(uint32_t words[kBootRngTotalWords]) {
  ENTROPY_SRC->CONF = CCCD_FIELD_SET(ENTROPY_SRC_CONF_RESVAL,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_MASK,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_POS,
                                     CCCD_MUBI4_TRUE);
  ENTROPY_SRC->MODULE_ENABLE = CCCD_MUBI4_TRUE;

  bool ok = false;
  if (CSRNG->REGWEN == 0u) {
    goto cleanup;
  }

  uint32_t ctrl = CCCD_FIELD_SET(CSRNG_CTRL_RESVAL, CSRNG_CTRL_ENABLE_MASK,
                                 CSRNG_CTRL_ENABLE_POS, CCCD_MUBI4_TRUE);
  ctrl = CCCD_FIELD_SET(ctrl, CSRNG_CTRL_SW_APP_ENABLE_MASK,
                        CSRNG_CTRL_SW_APP_ENABLE_POS, CCCD_MUBI4_TRUE);
  CSRNG->CTRL = ctrl;

  if (!csrng_submit(csrng_command(kCsrngInstantiate, 0u)) || !csrng_complete() ||
      !csrng_submit(csrng_command(kCsrngGenerate, kBootRngBlocks))) {
    goto cleanup;
  }

  for (unsigned blk = 0; blk < kBootRngBlocks; ++blk) {
    if (!csrng_wait_genbits()) {
      goto cleanup;
    }
    for (unsigned w = 0; w < kBootRngBlockWords; ++w) {
      words[blk * kBootRngBlockWords + w] = CSRNG->GENBITS;
    }
  }

  ok = csrng_complete() &&
       csrng_submit(csrng_command(kCsrngUninstantiate, 0u)) &&
       csrng_complete();

cleanup:
  boot_rng_clear();
  return ok;
}

void boot_rng_clear(void) {
  // Restore CSRNG and entropy_src to disabled reset state so firmware can
  // cleanly re-initialize them with its own configuration (e.g. EDN/AES).
  CSRNG->CTRL = CSRNG_CTRL_RESVAL;
  ENTROPY_SRC->MODULE_ENABLE = ENTROPY_SRC_MODULE_ENABLE_RESVAL;
  ENTROPY_SRC->CONF = ENTROPY_SRC_CONF_RESVAL;
}
