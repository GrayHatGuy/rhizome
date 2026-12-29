#pragma once
#include <stdint.h>
bool signedOnly();                                   // this build installs only signed files over Wi-Fi
bool signatureGood(const uint8_t hash[32], const uint8_t sig[64]);   // made with one of the keys in update_keys.h
