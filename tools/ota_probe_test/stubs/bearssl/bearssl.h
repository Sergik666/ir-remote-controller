#pragma once
#include <openssl/sha.h>
using br_sha256_context=SHA256_CTX;
inline void br_sha256_init(br_sha256_context* ctx){SHA256_Init(ctx);}
inline void br_sha256_update(br_sha256_context* ctx,const void* p,size_t n){SHA256_Update(ctx,p,n);}
inline void br_sha256_out(br_sha256_context* ctx,void* p){SHA256_Final(static_cast<unsigned char*>(p),ctx);}
