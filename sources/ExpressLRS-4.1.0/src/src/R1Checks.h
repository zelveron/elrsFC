// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
namespace R1Checks {
// Raw flash reads at the app offset are checked separately from mapped code.
// The Mini R1 uses the ESP32-S3 ROM image header. All tests are read-only.
template <typename Read>
bool imageHeader(Read read, uint32_t *baseline, bool first){
    uint32_t hdr[6]={};
    for(unsigned pass=0;pass<3;++pass){
        memset(hdr,0,sizeof(hdr));
        if(!read(0x10000u,hdr,sizeof(hdr)))return false;
        const uint8_t *b=reinterpret_cast<const uint8_t*>(hdr);
        if(b[0]!=0xe9 || b[1]<1 || b[1]>16 || b[12]!=9 || b[13]!=0)return false;
        if(first && pass==0)memcpy(baseline,hdr,sizeof(hdr));
        if(memcmp(hdr,baseline,sizeof(hdr)))return false;
    }
    return true;
}
}
