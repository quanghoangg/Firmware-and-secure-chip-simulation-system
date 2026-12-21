add_library(cccd_hal STATIC
  src/cccd_hal_aes.c
  src/cccd_hal_csrng.c
  src/cccd_hal_edn.c
  src/cccd_hal_entropy_src.c
  src/cccd_hal_flash.c
  src/cccd_hal_hmac.c
  src/cccd_hal_iso7816.c
  src/cccd_hal_iso14443.c
  src/cccd_hal_kmac.c
  src/cccd_hal_mont.c
  src/cccd_hal_otbn.c
  src/cccd_hal_rng.c
  src/cccd_hal_uart.c
)

target_include_directories(cccd_hal PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(cccd_hal PUBLIC cccd_arch)
