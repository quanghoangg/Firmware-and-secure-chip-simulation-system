#ifndef CCCD_FLASH_CTRL_REGS_H_
#define CCCD_FLASH_CTRL_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;                 /* 0x000: Interrupt State */
  __IO uint32_t INTR_ENABLE;                /* 0x004: Interrupt Enable */
  __O  uint32_t INTR_TEST;                  /* 0x008: Interrupt Test */
  __O  uint32_t ALERT_TEST;                 /* 0x00C: Alert Test */
  __IO uint32_t DIS;                        /* 0x010: Disable Flash */
  __IO uint32_t EXEC;                       /* 0x014: Execution Enable */
  __IO uint32_t INIT;                       /* 0x018: Controller Init */
  __I  uint32_t CTRL_REGWEN;                /* 0x01C: Control Reg Write Enable */
  __IO uint32_t CONTROL;                    /* 0x020: Control */
  __IO uint32_t ADDR;                       /* 0x024: Operation Address */
  __IO uint32_t PROG_TYPE_EN;               /* 0x028: Program Type Enable */
  __IO uint32_t ERASE_SUSPEND;              /* 0x02C: Erase Suspend */
  __IO uint32_t REGION_CFG_REGWEN[8];       /* 0x030..0x04C: Data Region Config REGWEN */
  __IO uint32_t MP_REGION_CFG[8];           /* 0x050..0x06C: Data Region Properties */
  __IO uint32_t MP_REGION[8];               /* 0x070..0x08C: Data Region Base/Size */
  __IO uint32_t DEFAULT_REGION;             /* 0x090: Default Region Properties */
  __IO uint32_t BANK0_INFO0_REGWEN[10];     /* 0x094..0x0B8: Bank0 Info0 REGWEN */
  __IO uint32_t BANK0_INFO0_PAGE_CFG[10];   /* 0x0BC..0x0E0: Bank0 Info0 Page Config */
  __IO uint32_t BANK0_INFO1_REGWEN;         /* 0x0E4: Bank0 Info1 REGWEN */
  __IO uint32_t BANK0_INFO1_PAGE_CFG;       /* 0x0E8: Bank0 Info1 Page Config */
  __IO uint32_t BANK0_INFO2_REGWEN[2];      /* 0x0EC..0x0F0: Bank0 Info2 REGWEN */
  __IO uint32_t BANK0_INFO2_PAGE_CFG[2];    /* 0x0F4..0x0F8: Bank0 Info2 Page Config */
  __IO uint32_t BANK1_INFO0_REGWEN[10];     /* 0x0FC..0x120: Bank1 Info0 REGWEN */
  __IO uint32_t BANK1_INFO0_PAGE_CFG[10];   /* 0x124..0x148: Bank1 Info0 Page Config */
  __IO uint32_t BANK1_INFO1_REGWEN;         /* 0x14C: Bank1 Info1 REGWEN */
  __IO uint32_t BANK1_INFO1_PAGE_CFG;       /* 0x150: Bank1 Info1 Page Config */
  __IO uint32_t BANK1_INFO2_REGWEN[2];      /* 0x154..0x158: Bank1 Info2 REGWEN */
  __IO uint32_t BANK1_INFO2_PAGE_CFG[2];    /* 0x15C..0x160: Bank1 Info2 Page Config */
  __IO uint32_t HW_INFO_CFG_OVERRIDE;       /* 0x164: HW Info Config Override */
  __IO uint32_t BANK_CFG_REGWEN;            /* 0x168: Bank Config REGWEN */
  __IO uint32_t MP_BANK_CFG_SHADOWED;       /* 0x16C: Bank Properties (Shadowed) */
  __IO uint32_t OP_STATUS;                  /* 0x170: Operation Status */
  __I  uint32_t STATUS;                     /* 0x174: Controller Status */
  __I  uint32_t DEBUG_STATE;                /* 0x178: Debug FSM State */
  __IO uint32_t ERR_CODE;                   /* 0x17C: Error Code */
  __I  uint32_t STD_FAULT_STATUS;           /* 0x180: Standard Fault Status */
  __I  uint32_t FAULT_STATUS;               /* 0x184: Customized Fault Status */
  __I  uint32_t ERR_ADDR;                   /* 0x188: Synchronous Error Address */
  __IO uint32_t ECC_SINGLE_ERR_CNT;         /* 0x18C: Single-Bit ECC Error Count */
  __I  uint32_t ECC_SINGLE_ERR_ADDR[2];     /* 0x190..0x194: Latest ECC Error Address */
  __IO uint32_t PHY_ALERT_CFG;              /* 0x198: PHY Alert Configuration */
  __I  uint32_t PHY_STATUS;                 /* 0x19C: Flash PHY Status */
  __IO uint32_t SCRATCH;                    /* 0x1A0: Scratch */
  __IO uint32_t FIFO_LVL;                   /* 0x1A4: FIFO Interrupt Levels */
  __IO uint32_t FIFO_RST;                   /* 0x1A8: FIFO Reset */
  __I  uint32_t CURR_FIFO_LVL;              /* 0x1AC: Current FIFO Levels */
  __O  uint32_t PROG_FIFO;                  /* 0x1B0: Program FIFO */
  __I  uint32_t RD_FIFO;                    /* 0x1B4: Read FIFO */
} CCCD_FLASH_CTRL_TypeDef;

_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, INTR_STATE)           == 0x000u, "FLASH_CTRL INTR_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, INTR_ENABLE)          == 0x004u, "FLASH_CTRL INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, INTR_TEST)            == 0x008u, "FLASH_CTRL INTR_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ALERT_TEST)           == 0x00Cu, "FLASH_CTRL ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, DIS)                  == 0x010u, "FLASH_CTRL DIS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, EXEC)                 == 0x014u, "FLASH_CTRL EXEC offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, INIT)                 == 0x018u, "FLASH_CTRL INIT offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, CTRL_REGWEN)          == 0x01Cu, "FLASH_CTRL CTRL_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, CONTROL)              == 0x020u, "FLASH_CTRL CONTROL offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ADDR)                 == 0x024u, "FLASH_CTRL ADDR offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, PROG_TYPE_EN)         == 0x028u, "FLASH_CTRL PROG_TYPE_EN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ERASE_SUSPEND)        == 0x02Cu, "FLASH_CTRL ERASE_SUSPEND offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, REGION_CFG_REGWEN)    == 0x030u, "FLASH_CTRL REGION_CFG_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, MP_REGION_CFG)        == 0x050u, "FLASH_CTRL MP_REGION_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, MP_REGION)            == 0x070u, "FLASH_CTRL MP_REGION offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, DEFAULT_REGION)       == 0x090u, "FLASH_CTRL DEFAULT_REGION offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO0_REGWEN)   == 0x094u, "FLASH_CTRL BANK0_INFO0_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO0_PAGE_CFG) == 0x0BCu, "FLASH_CTRL BANK0_INFO0_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO1_REGWEN)   == 0x0E4u, "FLASH_CTRL BANK0_INFO1_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO1_PAGE_CFG) == 0x0E8u, "FLASH_CTRL BANK0_INFO1_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO2_REGWEN)   == 0x0ECu, "FLASH_CTRL BANK0_INFO2_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK0_INFO2_PAGE_CFG) == 0x0F4u, "FLASH_CTRL BANK0_INFO2_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO0_REGWEN)   == 0x0FCu, "FLASH_CTRL BANK1_INFO0_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO0_PAGE_CFG) == 0x124u, "FLASH_CTRL BANK1_INFO0_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO1_REGWEN)   == 0x14Cu, "FLASH_CTRL BANK1_INFO1_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO1_PAGE_CFG) == 0x150u, "FLASH_CTRL BANK1_INFO1_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO2_REGWEN)   == 0x154u, "FLASH_CTRL BANK1_INFO2_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK1_INFO2_PAGE_CFG) == 0x15Cu, "FLASH_CTRL BANK1_INFO2_PAGE_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, HW_INFO_CFG_OVERRIDE) == 0x164u, "FLASH_CTRL HW_INFO_CFG_OVERRIDE offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, BANK_CFG_REGWEN)      == 0x168u, "FLASH_CTRL BANK_CFG_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, MP_BANK_CFG_SHADOWED) == 0x16Cu, "FLASH_CTRL MP_BANK_CFG_SHADOWED offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, OP_STATUS)            == 0x170u, "FLASH_CTRL OP_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, STATUS)               == 0x174u, "FLASH_CTRL STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, DEBUG_STATE)          == 0x178u, "FLASH_CTRL DEBUG_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ERR_CODE)             == 0x17Cu, "FLASH_CTRL ERR_CODE offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, STD_FAULT_STATUS)     == 0x180u, "FLASH_CTRL STD_FAULT_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, FAULT_STATUS)         == 0x184u, "FLASH_CTRL FAULT_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ERR_ADDR)             == 0x188u, "FLASH_CTRL ERR_ADDR offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ECC_SINGLE_ERR_CNT)   == 0x18Cu, "FLASH_CTRL ECC_SINGLE_ERR_CNT offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, ECC_SINGLE_ERR_ADDR)  == 0x190u, "FLASH_CTRL ECC_SINGLE_ERR_ADDR offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, PHY_ALERT_CFG)        == 0x198u, "FLASH_CTRL PHY_ALERT_CFG offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, PHY_STATUS)           == 0x19Cu, "FLASH_CTRL PHY_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, SCRATCH)              == 0x1A0u, "FLASH_CTRL SCRATCH offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, FIFO_LVL)             == 0x1A4u, "FLASH_CTRL FIFO_LVL offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, FIFO_RST)             == 0x1A8u, "FLASH_CTRL FIFO_RST offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, CURR_FIFO_LVL)        == 0x1ACu, "FLASH_CTRL CURR_FIFO_LVL offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, PROG_FIFO)            == 0x1B0u, "FLASH_CTRL PROG_FIFO offset");
_Static_assert(__builtin_offsetof(CCCD_FLASH_CTRL_TypeDef, RD_FIFO)              == 0x1B4u, "FLASH_CTRL RD_FIFO offset");

/* Hardware geometry and constants */
#define FLASH_CTRL_PARAM_REG_NUM_BANKS         (2u)
#define FLASH_CTRL_PARAM_REG_PAGES_PER_BANK    (16u)
#define FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES (64u)
#define FLASH_CTRL_PARAM_NUM_REGIONS           (8u)
#define FLASH_CTRL_PARAM_BYTES_PER_PAGE        (2048u)
#define FLASH_CTRL_PARAM_BYTES_PER_BANK        (32768u)
#define FLASH_CTRL_PARAM_EXEC_EN               (0xA26A38F7u)

/* INIT register */
#define FLASH_CTRL_INIT_RESVAL                 (0x0u)
#define FLASH_CTRL_INIT_VAL                    CCCD_BIT(0u)

/* CTRL_REGWEN register */
#define FLASH_CTRL_CTRL_REGWEN_RESVAL          (0x1u)
#define FLASH_CTRL_CTRL_REGWEN_EN              CCCD_BIT(0u)

/* CONTROL register */
#define FLASH_CTRL_CONTROL_RESVAL              (0x0u)
#define FLASH_CTRL_CONTROL_START               CCCD_BIT(0u)
#define FLASH_CTRL_CONTROL_OP_POS              (4u)
#define FLASH_CTRL_CONTROL_OP_MASK             (0x3u)
#define FLASH_CTRL_CONTROL_OP_READ             (0x0u)
#define FLASH_CTRL_CONTROL_OP_PROG             (0x1u)
#define FLASH_CTRL_CONTROL_OP_ERASE            (0x2u)
#define FLASH_CTRL_CONTROL_PROG_SEL            CCCD_BIT(6u)
#define FLASH_CTRL_CONTROL_ERASE_SEL           CCCD_BIT(7u)
#define FLASH_CTRL_CONTROL_PARTITION_SEL       CCCD_BIT(8u)
#define FLASH_CTRL_CONTROL_INFO_SEL_POS        (9u)
#define FLASH_CTRL_CONTROL_INFO_SEL_MASK       (0x3u)
#define FLASH_CTRL_CONTROL_NUM_POS             (16u)
#define FLASH_CTRL_CONTROL_NUM_MASK            (0xFFFu)

/* REGION_CFG_REGWEN[n] register */
#define FLASH_CTRL_REGION_CFG_REGWEN_RESVAL    (0x1u)
#define FLASH_CTRL_REGION_CFG_REGWEN_EN        CCCD_BIT(0u)

/* MP_REGION_CFG[n] register */
#define FLASH_CTRL_MP_REGION_CFG_RESVAL        (0x9999999u)
#define FLASH_CTRL_MP_REGION_CFG_EN_POS        (0u)
#define FLASH_CTRL_MP_REGION_CFG_EN_MASK       (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_RD_EN_POS     (4u)
#define FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK    (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_PROG_EN_POS   (8u)
#define FLASH_CTRL_MP_REGION_CFG_PROG_EN_MASK  (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_ERASE_EN_POS  (12u)
#define FLASH_CTRL_MP_REGION_CFG_ERASE_EN_MASK (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_SCRAMBLE_EN_POS  (16u)
#define FLASH_CTRL_MP_REGION_CFG_SCRAMBLE_EN_MASK (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_ECC_EN_POS    (20u)
#define FLASH_CTRL_MP_REGION_CFG_ECC_EN_MASK   (0xFu)
#define FLASH_CTRL_MP_REGION_CFG_HE_EN_POS     (24u)
#define FLASH_CTRL_MP_REGION_CFG_HE_EN_MASK    (0xFu)

/* MP_REGION[n] register */
#define FLASH_CTRL_MP_REGION_RESVAL            (0x0u)
#define FLASH_CTRL_MP_REGION_BASE_POS          (0u)
#define FLASH_CTRL_MP_REGION_BASE_MASK         (0x1Fu)
#define FLASH_CTRL_MP_REGION_SIZE_POS          (5u)
#define FLASH_CTRL_MP_REGION_SIZE_MASK         (0x3Fu)

/* DEFAULT_REGION register */
#define FLASH_CTRL_DEFAULT_REGION_RESVAL       (0x999999u)
#define FLASH_CTRL_DEFAULT_REGION_RD_EN_POS    (0u)
#define FLASH_CTRL_DEFAULT_REGION_RD_EN_MASK   (0xFu)
#define FLASH_CTRL_DEFAULT_REGION_PROG_EN_POS  (4u)
#define FLASH_CTRL_DEFAULT_REGION_PROG_EN_MASK (0xFu)
#define FLASH_CTRL_DEFAULT_REGION_ERASE_EN_POS  (8u)
#define FLASH_CTRL_DEFAULT_REGION_ERASE_EN_MASK (0xFu)

/* BANK_CFG_REGWEN / MP_BANK_CFG_SHADOWED registers */
#define FLASH_CTRL_BANK_CFG_REGWEN_BANK        CCCD_BIT(0u)
#define FLASH_CTRL_MP_BANK_CFG_ERASE_EN_0      CCCD_BIT(0u)
#define FLASH_CTRL_MP_BANK_CFG_ERASE_EN_1      CCCD_BIT(1u)

/* OP_STATUS register */
#define FLASH_CTRL_OP_STATUS_RESVAL            (0x0u)
#define FLASH_CTRL_OP_STATUS_DONE              CCCD_BIT(0u)
#define FLASH_CTRL_OP_STATUS_ERR               CCCD_BIT(1u)

/* STATUS register */
#define FLASH_CTRL_STATUS_RESVAL               (0xAu)
#define FLASH_CTRL_STATUS_RD_FULL              CCCD_BIT(0u)
#define FLASH_CTRL_STATUS_RD_EMPTY             CCCD_BIT(1u)
#define FLASH_CTRL_STATUS_PROG_FULL            CCCD_BIT(2u)
#define FLASH_CTRL_STATUS_PROG_EMPTY           CCCD_BIT(3u)
#define FLASH_CTRL_STATUS_INIT_WIP             CCCD_BIT(4u)
#define FLASH_CTRL_STATUS_INITIALIZED          CCCD_BIT(5u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_FLASH_CTRL_REGS_H_ */
