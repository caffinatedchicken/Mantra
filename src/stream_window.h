// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>
struct StreamWindow{
    std::array<unsigned char,65536> bytes;
    uint64_t base=0,pos=0;
    size_t valid=0;
    template<class Receive> size_t read(void *out,size_t n,Receive receive){
        size_t total=0;
        while(total<n){
            if(pos==base+valid){
                base=pos;valid=receive(bytes.data(),bytes.size());
                if(!valid)break;
            }
            size_t count=std::min(n-total,(size_t)(base+valid-pos));
            if(out)std::memcpy((unsigned char*)out+total,bytes.data()+(pos-base),count);
            pos+=count;total+=count;
        }
        return total;
    }
    template<class Receive,class Restart> bool seek(uint64_t target,Receive receive,Restart restart){
        if(target<base){
            if(!restart())return false;
            base=pos=valid=0;
        }
        if(target<=base+valid){pos=target;return true;}
        pos=base+valid;
        auto delta=target-pos;
        return read(nullptr,delta,receive)==delta;
    }
};
