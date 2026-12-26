#pragma once
#if defined(IR_REMOTE_C3_LOCAL_OTA)
// Independent version for the C3 OTA boot verification.
constexpr char FIRMWARE_VERSION[] = "1.8.4";
#else
constexpr char FIRMWARE_VERSION[] = "1.8.2";
#endif
