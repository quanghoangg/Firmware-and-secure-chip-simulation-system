#ifndef CCCD_ENTROPY_SRC_REGS_H_
#define CCCD_ENTROPY_SRC_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define ENTROPY_SRC_PARAM_OBSERVE_FIFO_DEPTH (32u)

typedef struct {
  __IO uint32_t INTR_STATE;                 /* 0x00: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;                /* 0x04: Interrupt enable */
  __O  uint32_t INTR_TEST;                  /* 0x08: Interrupt test */
  __O  uint32_t ALERT_TEST;                 /* 0x0C: Alert test */
  __IO uint32_t SW_REGUPD;                  /* 0x10: SW register update lock */
  __I  uint32_t REGWEN;                     /* 0x14: Control register write enable */
  __IO uint32_t MODULE_ENABLE;              /* 0x18: Module enable (MuBi4) */
  __IO uint32_t CONF;                       /* 0x1C: Configuration register */
  __IO uint32_t ENTROPY_CONTROL;            /* 0x20: Entropy routing/type control */
  __I  uint32_t ENTROPY_DATA;               /* 0x24: Entropy seed FIFO data */
  __IO uint32_t HEALTH_TEST_WINDOWS;        /* 0x28: Health test windows */
  __IO uint32_t THRESHOLD_ONEWAY;           /* 0x2C: Threshold one-way control */
  __IO uint32_t REPCNT_THRESHOLD;           /* 0x30: Repetition count threshold */
  __IO uint32_t REPCNTS_THRESHOLD;          /* 0x34: Repetition count symbol threshold */
  __IO uint32_t ADAPTP_HI_THRESHOLD;        /* 0x38: Adaptive proportion high threshold */
  __IO uint32_t ADAPTP_LO_THRESHOLD;        /* 0x3C: Adaptive proportion low threshold */
  __IO uint32_t ADAPTPS_THRESHOLD;          /* 0x40: Adaptive proportion symbol threshold */
  __IO uint32_t BUCKET_THRESHOLD;           /* 0x44: Bucket test threshold */
  __IO uint32_t MARKOV_HI_THRESHOLD;        /* 0x48: Markov high threshold */
  __IO uint32_t MARKOV_LO_THRESHOLD;        /* 0x4C: Markov low threshold */
  __IO uint32_t EXTHT_HI_THRESHOLD;         /* 0x50: External health test high threshold */
  __IO uint32_t EXTHT_LO_THRESHOLD;         /* 0x54: External health test low threshold */
  __IO uint32_t HT_WATERMARK_NUM;           /* 0x58: Health test watermark selector */
  __I  uint32_t HT_WATERMARK;               /* 0x5C: Health test watermark value */
  __I  uint32_t REPCNT_TOTAL_FAILS;         /* 0x60: RepCnt total fail count */
  __I  uint32_t REPCNTS_TOTAL_FAILS;        /* 0x64: RepCntS total fail count */
  __I  uint32_t ADAPTP_HI_TOTAL_FAILS;      /* 0x68: AdaptP high total fail count */
  __I  uint32_t ADAPTP_LO_TOTAL_FAILS;      /* 0x6C: AdaptP low total fail count */
  __I  uint32_t ADAPTPS_TOTAL_FAILS;        /* 0x70: AdaptPS total fail count */
  __I  uint32_t BUCKET_TOTAL_FAILS;         /* 0x74: Bucket total fail count */
  __I  uint32_t MARKOV_HI_TOTAL_FAILS;      /* 0x78: Markov high total fail count */
  __I  uint32_t MARKOV_LO_TOTAL_FAILS;      /* 0x7C: Markov low total fail count */
  __I  uint32_t EXTHT_HI_TOTAL_FAILS;       /* 0x80: ExtHT high total fail count */
  __I  uint32_t EXTHT_LO_TOTAL_FAILS;       /* 0x84: ExtHT low total fail count */
  __IO uint32_t ALERT_THRESHOLD;            /* 0x88: Alert threshold */
  __I  uint32_t ALERT_SUMMARY_FAIL_COUNTS;  /* 0x8C: Alert summary fail count */
  __I  uint32_t ALERT_FAIL_COUNTS;          /* 0x90: Alert fail counts */
  __I  uint32_t EXTHT_FAIL_COUNTS;          /* 0x94: ExtHT alert fail counts */
  __IO uint32_t FW_OV_CONTROL;              /* 0x98: Firmware override control */
  __IO uint32_t FW_OV_SHA3_START;           /* 0x9C: Firmware override SHA3 start */
  __I  uint32_t FW_OV_WR_FIFO_FULL;         /* 0xA0: Firmware override write FIFO full */
  __IO uint32_t FW_OV_RD_FIFO_OVERFLOW;     /* 0xA4: Firmware override read FIFO overflow */
  __I  uint32_t FW_OV_RD_DATA;              /* 0xA8: Firmware override read data */
  __O  uint32_t FW_OV_WR_DATA;              /* 0xAC: Firmware override write data */
  __IO uint32_t OBSERVE_FIFO_THRESH;        /* 0xB0: Observe FIFO threshold */
  __I  uint32_t OBSERVE_FIFO_DEPTH;         /* 0xB4: Observe FIFO depth */
  __I  uint32_t DEBUG_STATUS;               /* 0xB8: Debug status */
  __IO uint32_t RECOV_ALERT_STS;            /* 0xBC: Recoverable alert status */
  __I  uint32_t ERR_CODE;                   /* 0xC0: Fatal error code */
  __IO uint32_t ERR_CODE_TEST;              /* 0xC4: Error code test */
  __I  uint32_t MAIN_SM_STATE;              /* 0xC8: Main FSM state */
} ENTROPY_SRC_TypeDef;

_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, INTR_STATE)                == 0x00u, "ENTROPY_SRC INTR_STATE offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, INTR_ENABLE)               == 0x04u, "ENTROPY_SRC INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, INTR_TEST)                 == 0x08u, "ENTROPY_SRC INTR_TEST offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ALERT_TEST)                == 0x0Cu, "ENTROPY_SRC ALERT_TEST offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, SW_REGUPD)                 == 0x10u, "ENTROPY_SRC SW_REGUPD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, REGWEN)                    == 0x14u, "ENTROPY_SRC REGWEN offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MODULE_ENABLE)             == 0x18u, "ENTROPY_SRC MODULE_ENABLE offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, CONF)                      == 0x1Cu, "ENTROPY_SRC CONF offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ENTROPY_CONTROL)           == 0x20u, "ENTROPY_SRC ENTROPY_CONTROL offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ENTROPY_DATA)              == 0x24u, "ENTROPY_SRC ENTROPY_DATA offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, HEALTH_TEST_WINDOWS)       == 0x28u, "ENTROPY_SRC HEALTH_TEST_WINDOWS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, THRESHOLD_ONEWAY)          == 0x2Cu, "ENTROPY_SRC THRESHOLD_ONEWAY offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, REPCNT_THRESHOLD)          == 0x30u, "ENTROPY_SRC REPCNT_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, REPCNTS_THRESHOLD)         == 0x34u, "ENTROPY_SRC REPCNTS_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTP_HI_THRESHOLD)       == 0x38u, "ENTROPY_SRC ADAPTP_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTP_LO_THRESHOLD)       == 0x3Cu, "ENTROPY_SRC ADAPTP_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTPS_THRESHOLD)         == 0x40u, "ENTROPY_SRC ADAPTPS_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, BUCKET_THRESHOLD)          == 0x44u, "ENTROPY_SRC BUCKET_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MARKOV_HI_THRESHOLD)       == 0x48u, "ENTROPY_SRC MARKOV_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MARKOV_LO_THRESHOLD)       == 0x4Cu, "ENTROPY_SRC MARKOV_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, EXTHT_HI_THRESHOLD)        == 0x50u, "ENTROPY_SRC EXTHT_HI_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, EXTHT_LO_THRESHOLD)        == 0x54u, "ENTROPY_SRC EXTHT_LO_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, HT_WATERMARK_NUM)          == 0x58u, "ENTROPY_SRC HT_WATERMARK_NUM offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, HT_WATERMARK)              == 0x5Cu, "ENTROPY_SRC HT_WATERMARK offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, REPCNT_TOTAL_FAILS)        == 0x60u, "ENTROPY_SRC REPCNT_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, REPCNTS_TOTAL_FAILS)       == 0x64u, "ENTROPY_SRC REPCNTS_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTP_HI_TOTAL_FAILS)     == 0x68u, "ENTROPY_SRC ADAPTP_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTP_LO_TOTAL_FAILS)     == 0x6Cu, "ENTROPY_SRC ADAPTP_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ADAPTPS_TOTAL_FAILS)       == 0x70u, "ENTROPY_SRC ADAPTPS_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, BUCKET_TOTAL_FAILS)        == 0x74u, "ENTROPY_SRC BUCKET_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MARKOV_HI_TOTAL_FAILS)     == 0x78u, "ENTROPY_SRC MARKOV_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MARKOV_LO_TOTAL_FAILS)     == 0x7Cu, "ENTROPY_SRC MARKOV_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, EXTHT_HI_TOTAL_FAILS)      == 0x80u, "ENTROPY_SRC EXTHT_HI_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, EXTHT_LO_TOTAL_FAILS)      == 0x84u, "ENTROPY_SRC EXTHT_LO_TOTAL_FAILS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ALERT_THRESHOLD)           == 0x88u, "ENTROPY_SRC ALERT_THRESHOLD offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ALERT_SUMMARY_FAIL_COUNTS) == 0x8Cu, "ENTROPY_SRC ALERT_SUMMARY_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ALERT_FAIL_COUNTS)         == 0x90u, "ENTROPY_SRC ALERT_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, EXTHT_FAIL_COUNTS)         == 0x94u, "ENTROPY_SRC EXTHT_FAIL_COUNTS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_CONTROL)             == 0x98u, "ENTROPY_SRC FW_OV_CONTROL offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_SHA3_START)          == 0x9Cu, "ENTROPY_SRC FW_OV_SHA3_START offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_WR_FIFO_FULL)        == 0xA0u, "ENTROPY_SRC FW_OV_WR_FIFO_FULL offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_RD_FIFO_OVERFLOW)    == 0xA4u, "ENTROPY_SRC FW_OV_RD_FIFO_OVERFLOW offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_RD_DATA)             == 0xA8u, "ENTROPY_SRC FW_OV_RD_DATA offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, FW_OV_WR_DATA)             == 0xACu, "ENTROPY_SRC FW_OV_WR_DATA offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, OBSERVE_FIFO_THRESH)       == 0xB0u, "ENTROPY_SRC OBSERVE_FIFO_THRESH offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, OBSERVE_FIFO_DEPTH)        == 0xB4u, "ENTROPY_SRC OBSERVE_FIFO_DEPTH offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, DEBUG_STATUS)              == 0xB8u, "ENTROPY_SRC DEBUG_STATUS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, RECOV_ALERT_STS)           == 0xBCu, "ENTROPY_SRC RECOV_ALERT_STS offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ERR_CODE)                  == 0xC0u, "ENTROPY_SRC ERR_CODE offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, ERR_CODE_TEST)             == 0xC4u, "ENTROPY_SRC ERR_CODE_TEST offset");
_Static_assert(__builtin_offsetof(ENTROPY_SRC_TypeDef, MAIN_SM_STATE)             == 0xC8u, "ENTROPY_SRC MAIN_SM_STATE offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define ENTROPY_SRC_INTR_ES_ENTROPY_VALID_BIT      (0u)
#define ENTROPY_SRC_INTR_ES_HEALTH_TEST_FAILED_BIT (1u)
#define ENTROPY_SRC_INTR_ES_OBSERVE_FIFO_READY_BIT (2u)
#define ENTROPY_SRC_INTR_ES_FATAL_ERR_BIT          (3u)

/* REGWEN register */
#define ENTROPY_SRC_REGWEN_BIT (0u)

/* MODULE_ENABLE register */
#define ENTROPY_SRC_MODULE_ENABLE_RESVAL (0x9u)
#define ENTROPY_SRC_MODULE_ENABLE_MASK   (0xFu)
#define ENTROPY_SRC_MODULE_ENABLE_SHIFT  (0u)

/* CONF register */
#define ENTROPY_SRC_CONF_RESVAL                      (0x999999u)
#define ENTROPY_SRC_CONF_FIPS_ENABLE_MASK            (0xFu)
#define ENTROPY_SRC_CONF_FIPS_ENABLE_SHIFT           (0u)
#define ENTROPY_SRC_CONF_FIPS_FLAG_MASK              (0xFu)
#define ENTROPY_SRC_CONF_FIPS_FLAG_SHIFT             (4u)
#define ENTROPY_SRC_CONF_RNG_FIPS_MASK               (0xFu)
#define ENTROPY_SRC_CONF_RNG_FIPS_SHIFT              (8u)
#define ENTROPY_SRC_CONF_RNG_BIT_ENABLE_MASK         (0xFu)
#define ENTROPY_SRC_CONF_RNG_BIT_ENABLE_SHIFT        (12u)
#define ENTROPY_SRC_CONF_THRESHOLD_SCOPE_MASK        (0xFu)
#define ENTROPY_SRC_CONF_THRESHOLD_SCOPE_SHIFT       (16u)
#define ENTROPY_SRC_CONF_ENTROPY_DATA_REG_ENABLE_MASK  (0xFu)
#define ENTROPY_SRC_CONF_ENTROPY_DATA_REG_ENABLE_SHIFT (20u)
#define ENTROPY_SRC_CONF_RNG_BIT_SEL_MASK            (0xFFu)
#define ENTROPY_SRC_CONF_RNG_BIT_SEL_SHIFT           (24u)

/* ENTROPY_CONTROL register */
#define ENTROPY_SRC_ENTROPY_CONTROL_RESVAL                            (0x699u)
#define ENTROPY_SRC_ENTROPY_CONTROL_ES_ROUTE_MASK                     (0xFu)
#define ENTROPY_SRC_ENTROPY_CONTROL_ES_ROUTE_SHIFT                    (0u)
#define ENTROPY_SRC_ENTROPY_CONTROL_ES_TYPE_MASK                      (0xFu)
#define ENTROPY_SRC_ENTROPY_CONTROL_ES_TYPE_SHIFT                     (4u)
#define ENTROPY_SRC_ENTROPY_CONTROL_ESFINAL_FIFO_CLEAR_DISABLED_MASK  (0xFu)
#define ENTROPY_SRC_ENTROPY_CONTROL_ESFINAL_FIFO_CLEAR_DISABLED_SHIFT (8u)

/* DEBUG_STATUS register */
#define ENTROPY_SRC_DEBUG_STATUS_MAIN_SM_IDLE_BIT      (16u)
#define ENTROPY_SRC_DEBUG_STATUS_MAIN_SM_BOOT_DONE_BIT (17u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_ENTROPY_SRC_REGS_H_ */
