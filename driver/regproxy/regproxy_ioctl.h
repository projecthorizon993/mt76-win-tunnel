/* SPDX-License-Identifier: MIT */
/* Shared between mt76_regproxy UMDF driver and mt76_win_engine. */
#pragma once
#include <initguid.h>

/* {7c4f2a10-5b3e-4d8a-9c12-6e8b4a0d7925} */
DEFINE_GUID(GUID_DEVINTERFACE_MT76_REGPROXY, 0x7c4f2a10, 0x5b3e, 0x4d8a,
            0x9c, 0x12, 0x6e, 0x8b, 0x4a, 0x0d, 0x79, 0x25);

#define REGPROXY_VERSION 2u
#define REGPROXY_MAX_OPS 4096u
#define REGPROXY_MAX_CLOSE_OPS 32u

#define IOCTL_REGPROXY_GET_INFO                                                \
  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_REGPROXY_BATCH                                                   \
  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_REGPROXY_SET_CLOSE_OPS                                           \
  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)

enum {
  REGPROXY_READ = 0,
  REGPROXY_WRITE = 1,
  REGPROXY_SET_BITS = 2,
  REGPROXY_CLEAR_BITS = 3,
};

#pragma pack(push, 1)
typedef struct _REGPROXY_INFO {
  unsigned int version;
  unsigned int bar_len;
  unsigned long long bar_phys;
  unsigned int direct_mapped;
} REGPROXY_INFO;

typedef struct _REGPROXY_OP {
  unsigned int offset;
  unsigned int value;
  unsigned char width; /* 1, 2, or 4 */
  unsigned char kind;  /* REGPROXY_READ..REGPROXY_CLEAR_BITS */
  unsigned short reserved;
} REGPROXY_OP;
#pragma pack(pop)
