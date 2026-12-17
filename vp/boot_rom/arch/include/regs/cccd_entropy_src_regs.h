#ifndef CCCD_ENTROPY_SRC_REGS_H_
#define CCCD_ENTROPY_SRC_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;               /* 0x00: Interrupt State */
  __IO uint32_t INTR_ENABLE;              /* 0x04: Interrupt Enable */
  __O  uint32_t INTR_TEST;                /* 0x08: Interrupt Test */
  __O  uint32_t ALERT_TEST;               /* 0x0C: Alert Test */
  __IO uint32_t SW_REGUPD;                /* 0x10: Control/Threshold Write Enable */
  __I  uint32_t REGWEN;                   /* 0x14: Control Registers Write Enable */
  __IO uint32_t MODULE_ENABLE;            /* 0x18: Module Enable */
  __IO uint32_t CONF;                     /* 0x1C: Configuration */
  __IO uint32_t ENTROPY_CONTROL;          /* 0x20: Entropy Control */
  __I  uint32_t ENTROPY_DATA;             /* 0x24: Entropy Data Bits */
  __IO uint32_t HEALTH_TEST_WINDOWS;      /* 0x28: Health Test Windows */
  __IO uint32_t THRESHOLD_ONEWAY;         /* 0x2C: Threshold One-Way Control */
  __IO uint32_t REPCNT_THRESHOLD;         /* 0x30: Repetition Count Threshold */
  __IO uint32_t REPCNTS_THRESHOLD;        /* 0x34: Repetition Count Symbol Threshold */
  __IO uint32_t ADAPTP_HI_THRESHOLD;      /* 0x38: Adaptive Proportion High Threshold */
  __IO uint32_t ADAPTP_LO_THRESHOLD;      /* 0x3C: Adaptive Proportion Low Threshold */
  __IO uint32_t ADAPTPS_THRESHOLD;        /* 0x40: Adaptive Proportion Symbol Threshold */
  __IO uint32_t BUCKET_THRESHOLD;         /* 0x44: Bucket Test Threshold */
  __IO uint32_t MARKOV_HI_THRESHOLD;      /* 0x48: Markov High Threshold */
  __IO uint32_t MARKOV_LO_THRESHOLD;      /* 0x4C: Markov Low Threshold */
  __IO uint32_t EXTHT_HI_THRESHOLD;       /* 0x50: External HT High Threshold */
  __IO uint32_t EXTHT_LO_THRESHOLD;       /* 0x54: External HT Low Threshold */
  __IO uint32_t HT_WATERMARK_NUM;         /* 0x58: Health Test Watermark Number */
  __I  uint32_t HT_WATERMARK;             /* 0x5C: Health Test Watermark */
  __I  uint32_t REPCNT_TOTAL_FAILS;       /* 0x60: Repetition Count Total Fails */
  __I  uint32_t REPCNTS_TOTAL_FAILS;      /* 0x64: Repetition Count Symbol Total Fails */
  __I  uint32_t ADAPTP_HI_TOTAL_FAILS;    /* 0x68: Adaptive Proportion Hi Total Fails */
  __I  uint32_t ADAPTP_LO_TOTAL_FAILS;    /* 0x6C: Adaptive Proportion Lo Total Fails */
  __I  uint32_t ADAPTPS_TOTAL_FAILS;      /* 0x70: Adaptive Proportion Sym Total Fails */
  __I  uint32_t BUCKET_TOTAL_FAILS;       /* 0x74: Bucket Total Fails */
  __I  uint32_t MARKOV_HI_TOTAL_FAILS;    /* 0x78: Markov High Total Fails */
  __I  uint32_t MARKOV_LO_TOTAL_FAILS;    /* 0x7C: Markov Low Total Fails */
  __I  uint32_t EXTHT_HI_TOTAL_FAILS;     /* 0x80: External HT High Total Fails */
  __I  uint32_t EXTHT_LO_TOTAL_FAILS;     /* 0x84: External HT Low Total Fails */
  __IO uint32_t ALERT_THRESHOLD;          /* 0x88: Alert Threshold */
  __I  uint32_t ALERT_SUMMARY_FAIL_COUNTS;/* 0x8C: Alert Summary Fail Counts */
  __I  uint32_t ALERT_FAIL_COUNTS;        /* 0x90: Alert Fail Counts */
  __I  uint32_t EXTHT_FAIL_COUNTS;        /* 0x94: External HT Fail Counts */
  __IO uint32_t FW_OV_CONTROL;            /* 0x98: Firmware Override Control */
  __IO uint32_t FW_OV_SHA3_START;         /* 0x9C: Firmware Override SHA3 Start */
  __I  uint32_t FW_OV_WR_FIFO_FULL;       /* 0xA0: Firmware Override Write FIFO Full */
  __I  uint32_t FW_OV_RD_FIFO_OVERFLOW;   /* 0xA4: Firmware Override Read FIFO Overflow */
  __I  uint32_t FW_OV_RD_DATA;            /* 0xA8: Firmware Override Read Data */
  __O  uint32_t FW_OV_WR_DATA;            /* 0xAC: Firmware Override Write Data */
  __IO uint32_t OBSERVE_FIFO_THRESH;      /* 0xB0: Observe FIFO Threshold */
  __I  uint32_t OBSERVE_FIFO_DEPTH;       /* 0xB4: Observe FIFO Depth */
  __I  uint32_t DEBUG_STATUS;             /* 0xB8: Debug Status */
  __IO uint32_t RECOV_ALERT_STS;          /* 0xBC: Recoverable Alert Status */
  __I  uint32_t ERR_CODE;                 /* 0xC0: Error Code */
  __IO uint32_t ERR_CODE_TEST;            /* 0xC4: Error Code Test */
  __I  uint32_t MAIN_SM_STATE;            /* 0xC8: Main State Machine State */
} CCCD_ENTROPY_SRC_TypeDef;

_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, INTR_STATE)                == 0x00u, "ENTROPY_SRC INTR_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, INTR_ENABLE)               == 0x04u, "ENTROPY_SRC INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, INTR_TEST)                 == 0x08u, "ENTROPY_SRC INTR_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ALERT_TEST)                == 0x0Cu, "ENTROPY_SRC ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, SW_REGUPD)                 == 0x10u, "ENTROPY_SRC SW_REGUPD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, REGWEN)                    == 0x14u, "ENTROPY_SRC REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MODULE_ENABLE)             == 0x18u, "ENTROPY_SRC MODULE_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, CONF)                      == 0x1Cu, "ENTROPY_SRC CONF offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ENTROPY_CONTROL)           == 0x20u, "ENTROPY_SRC ENTROPY_CONTROL offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ENTROPY_DATA)              == 0x24u, "ENTROPY_SRC ENTROPY_DATA offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, HEALTH_TEST_WINDOWS)       == 0x28u, "ENTROPY_SRC HEALTH_TEST_WINDOWS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, THRESHOLD_ONEWAY)          == 0x2Cu, "ENTROPY_SRC THRESHOLD_ONEWAY offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, REPCNT_THRESHOLD)          == 0x30u, "ENTROPY_SRC REPCNT_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, REPCNTS_THRESHOLD)         == 0x34u, "ENTROPY_SRC REPCNTS_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTP_HI_THRESHOLD)       == 0x38u, "ENTROPY_SRC ADAPTP_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTP_LO_THRESHOLD)       == 0x3Cu, "ENTROPY_SRC ADAPTP_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTPS_THRESHOLD)         == 0x40u, "ENTROPY_SRC ADAPTPS_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, BUCKET_THRESHOLD)          == 0x44u, "ENTROPY_SRC BUCKET_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MARKOV_HI_THRESHOLD)       == 0x48u, "ENTROPY_SRC MARKOV_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MARKOV_LO_THRESHOLD)       == 0x4Cu, "ENTROPY_SRC MARKOV_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, EXTHT_HI_THRESHOLD)        == 0x50u, "ENTROPY_SRC EXTHT_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, EXTHT_LO_THRESHOLD)        == 0x54u, "ENTROPY_SRC EXTHT_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, HT_WATERMARK_NUM)          == 0x58u, "ENTROPY_SRC HT_WATERMARK_NUM offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, HT_WATERMARK)              == 0x5Cu, "ENTROPY_SRC HT_WATERMARK offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, REPCNT_TOTAL_FAILS)        == 0x60u, "ENTROPY_SRC REPCNT_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, REPCNTS_TOTAL_FAILS)       == 0x64u, "ENTROPY_SRC REPCNTS_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTP_HI_TOTAL_FAILS)     == 0x68u, "ENTROPY_SRC ADAPTP_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTP_LO_TOTAL_FAILS)     == 0x6Cu, "ENTROPY_SRC ADAPTP_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ADAPTPS_TOTAL_FAILS)       == 0x70u, "ENTROPY_SRC ADAPTPS_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, BUCKET_TOTAL_FAILS)        == 0x74u, "ENTROPY_SRC BUCKET_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MARKOV_HI_TOTAL_FAILS)     == 0x78u, "ENTROPY_SRC MARKOV_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MARKOV_LO_TOTAL_FAILS)     == 0x7Cu, "ENTROPY_SRC MARKOV_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, EXTHT_HI_TOTAL_FAILS)      == 0x80u, "ENTROPY_SRC EXTHT_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, EXTHT_LO_TOTAL_FAILS)      == 0x84u, "ENTROPY_SRC EXTHT_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ALERT_THRESHOLD)           == 0x88u, "ENTROPY_SRC ALERT_THRESHOLD offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ALERT_SUMMARY_FAIL_COUNTS) == 0x8Cu, "ENTROPY_SRC ALERT_SUMMARY_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ALERT_FAIL_COUNTS)         == 0x90u, "ENTROPY_SRC ALERT_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, EXTHT_FAIL_COUNTS)         == 0x94u, "ENTROPY_SRC EXTHT_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_CONTROL)             == 0x98u, "ENTROPY_SRC FW_OV_CONTROL offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_SHA3_START)          == 0x9Cu, "ENTROPY_SRC FW_OV_SHA3_START offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_WR_FIFO_FULL)        == 0xA0u, "ENTROPY_SRC FW_OV_WR_FIFO_FULL offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_RD_FIFO_OVERFLOW)    == 0xA4u, "ENTROPY_SRC FW_OV_RD_FIFO_OVERFLOW offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_RD_DATA)             == 0xA8u, "ENTROPY_SRC FW_OV_RD_DATA offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, FW_OV_WR_DATA)             == 0xACu, "ENTROPY_SRC FW_OV_WR_DATA offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, OBSERVE_FIFO_THRESH)       == 0xB0u, "ENTROPY_SRC OBSERVE_FIFO_THRESH offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, OBSERVE_FIFO_DEPTH)        == 0xB4u, "ENTROPY_SRC OBSERVE_FIFO_DEPTH offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, DEBUG_STATUS)              == 0xB8u, "ENTROPY_SRC DEBUG_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, RECOV_ALERT_STS)           == 0xBCu, "ENTROPY_SRC RECOV_ALERT_STS offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ERR_CODE)                  == 0xC0u, "ENTROPY_SRC ERR_CODE offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, ERR_CODE_TEST)             == 0xC4u, "ENTROPY_SRC ERR_CODE_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_ENTROPY_SRC_TypeDef, MAIN_SM_STATE)             == 0xC8u, "ENTROPY_SRC MAIN_SM_STATE offset");

/* MODULE_ENABLE register */
#define ENTROPY_SRC_MODULE_ENABLE_RESVAL (0x9u)
#define ENTROPY_SRC_MODULE_ENABLE_POS    (0u)
#define ENTROPY_SRC_MODULE_ENABLE_MASK   (0xFu)

/* CONF register */
#define ENTROPY_SRC_CONF_RESVAL                   (0x999999u)
#define ENTROPY_SRC_CONF_FIPS_ENABLE_POS          (0u)
#define ENTROPY_SRC_CONF_FIPS_ENABLE_MASK         (0xFu)
#define ENTROPY_SRC_CONF_FIPS_FLAG_POS            (4u)
#define ENTROPY_SRC_CONF_FIPS_FLAG_MASK           (0xFu)
#define ENTROPY_SRC_CONF_RNG_FIPS_POS             (8u)
#define ENTROPY_SRC_CONF_RNG_FIPS_MASK            (0xFu)
#define ENTROPY_SRC_CONF_RNG_BIT_ENABLE_POS       (12u)
#define ENTROPY_SRC_CONF_RNG_BIT_ENABLE_MASK      (0xFu)
#define ENTROPY_SRC_CONF_THRESHOLD_SCOPE_POS      (16u)
#define ENTROPY_SRC_CONF_THRESHOLD_SCOPE_MASK     (0xFu)
#define ENTROPY_SRC_CONF_ENTROPY_DATA_REG_EN_POS  (20u)
#define ENTROPY_SRC_CONF_ENTROPY_DATA_REG_EN_MASK (0xFu)
#define ENTROPY_SRC_CONF_RNG_BIT_SEL_POS          (24u)
#define ENTROPY_SRC_CONF_RNG_BIT_SEL_MASK         (0xFFu)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_ENTROPY_SRC_REGS_H_ */
