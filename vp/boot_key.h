// ECDSA-P256 public key embedded in the VP boot ROM (matches sw/boot_dev_key.pem).
// To regenerate when rotating signing keys:
//   python3 sw/tools/sign_fw.py public-key <key.pem> vp/boot_key.h

#include <stdint.h>

static const uint32_t kBootPublicX[8] = {
    0xcfb3eea4u, 0x0f89aea2u, 0x5154021cu, 0x5bdf8672u,
    0x8062cc23u, 0x3721f85au, 0x8028fd27u, 0x10f1bc05u,
};
static const uint32_t kBootPublicY[8] = {
    0x9686c49eu, 0x3472ae31u, 0x5dd0d718u, 0xdbc9b654u,
    0x78d649dcu, 0xc243e34fu, 0x1ab6fa17u, 0x4f425a6bu,
};
