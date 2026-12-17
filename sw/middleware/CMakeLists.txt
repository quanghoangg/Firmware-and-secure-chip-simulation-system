add_library(cccd_middleware STATIC
  src/cccd_ecdsa_p256.c
  src/cccd_iso7816_t0.c
)

target_include_directories(cccd_middleware PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(cccd_middleware PUBLIC cccd_hal)
