#pragma once
#include <openssl/sha.h>
using mbedtls_sha256_context=SHA256_CTX;
inline void mbedtls_sha256_init(mbedtls_sha256_context*) {}
inline void mbedtls_sha256_free(mbedtls_sha256_context*) {}
inline int mbedtls_sha256_starts_ret(mbedtls_sha256_context* c,int sha224){return sha224||!SHA256_Init(c)?-1:0;}
inline int mbedtls_sha256_update_ret(mbedtls_sha256_context* c,const unsigned char* p,size_t n){return SHA256_Update(c,p,n)?0:-1;}
inline int mbedtls_sha256_finish_ret(mbedtls_sha256_context* c,unsigned char* p){return SHA256_Final(p,c)?0:-1;}
