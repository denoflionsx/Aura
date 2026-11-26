#ifndef COMPRESSEDNUMBERS_H
#define COMPRESSEDNUMBERS_H

char* __DecodeUnsignedNumber(char*, unsigned int*);
char* __DecodeSignedNumber(char*, int*);

// Exception records pack 32-bit addresses in the EE's little-endian byte order.
inline char* __DecodeAddress(char* data, void** result)
{
    unsigned int address = ((const unsigned char*)data)[0] | (((const unsigned char*)data)[1] << 8) | (((const unsigned char*)data)[2] << 16)
        | ((unsigned int)((const unsigned char*)data)[3] << 24);

    *result = (void*)address;
    return data + 4;
}

#endif
