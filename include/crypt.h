/*
    Cryptographic library for embedded IoT applications.

    The crypt library provides a minimal set of cryptographic functions for connected devices.
    It provides Base64 encoding/decoding, SHA1/SHA256/SHA512 hashing, HMAC-SHA256 message authentication,
    Bcrypt password hashing, and random data generation.
    Designed for minimal memory footprint with optional MbedTLS/OpenSSL backend integration.
    MD5 is provided for legacy backwards compatibility and is not recommended for new applications.
 */
#pragma once

#ifndef _h_CRYPT
#define _h_CRYPT 1

/********************************** Product ***********************************/

#ifndef ME_NAME
    #define ME_NAME  "crypt"
#endif
#ifndef ME_TITLE
    #define ME_TITLE "Crypto library"
#endif

/********************************** Includes **********************************/

#include "r.h"

/*********************************** Defines **********************************/

#ifndef ME_COM_CRYPT
    #define ME_COM_CRYPT 1                  /** Enable the Crypt module */
#endif

/*
    TLS provider paths. Override with -DME_COM_OPENSSL_PATH or -DME_COM_MBEDTLS_PATH
 */
#if ME_COM_OPENSSL
    #ifndef ME_COM_OPENSSL_PATH
        #if __APPLE__
            #define ME_COM_OPENSSL_PATH "/opt/homebrew"
        #else
            #define ME_COM_OPENSSL_PATH "/usr"
        #endif
    #endif
#endif
#if ME_COM_MBEDTLS
    #ifndef ME_COM_MBEDTLS_PATH
        #define ME_COM_MBEDTLS_PATH "/usr"
    #endif
#endif
#ifndef ME_CRYPT_MAX_PASSWORD
    #define ME_CRYPT_MAX_PASSWORD   64              /** Maximum password length */
#endif
#ifndef ME_CRYPT_MAX_ROUNDS
    #define ME_CRYPT_MAX_ROUNDS     65536           /** Maximum Blowfish rounds accepted when hashing or checking */
#endif
#ifndef ME_CRYPT_MAX_ID
    #define ME_CRYPT_MAX_ID         1024            /** Maximum length of an identifier from cryptID */
#endif
#ifndef ME_CRYPT_BASE64
    #define ME_CRYPT_BASE64         1               /** Enable Base64 encoding support */
#endif
#ifndef ME_CRYPT_MD5
    #define ME_CRYPT_MD5            1               /** Enable MD5 legacy support */
#endif
#ifndef ME_CRYPT_SHA1
    #define ME_CRYPT_SHA1           1               /** Enable SHA1 hashing support */
#endif
#ifndef ME_CRYPT_SHA256
    #define ME_CRYPT_SHA256         1               /** Enable SHA256 hashing support */
#endif
#ifndef ME_CRYPT_SHA512
    #define ME_CRYPT_SHA512         1               /** Enable SHA512 hashing support */
#endif
/*
    Bcrypt requires Base64; HMAC-SHA256 requires SHA256. Default their primitives on, and reject explicitly
    incompatible settings.
 */
#ifndef ME_CRYPT_BCRYPT
    #define ME_CRYPT_BCRYPT         ME_CRYPT_BASE64 /** Enable Bcrypt password hashing */
#endif
#ifndef ME_CRYPT_HMAC
    #define ME_CRYPT_HMAC           ME_CRYPT_SHA256 /** Enable HMAC support */
#endif
#ifndef ME_CRYPT_MBEDTLS
    #define ME_CRYPT_MBEDTLS        0               /** Enable MbedTLS additional crypto support */
#endif
#ifndef ME_CRYPT_GETENTROPY
/*
    Use getentropy() as the primary Unix entropy source. It never blocks once the kernel pool is
    seeded and needs no file descriptor. Platforms without it fall back to /dev/urandom.
 */
    #if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
        #define ME_CRYPT_GETENTROPY 1
    #elif defined(__linux__) && defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 25))
        #define ME_CRYPT_GETENTROPY 1
    #else
        #define ME_CRYPT_GETENTROPY 0       /** Enable getentropy() as the entropy source */
    #endif
#endif
#if ME_CRYPT_BCRYPT && !ME_CRYPT_BASE64
    #error "ME_CRYPT_BCRYPT requires ME_CRYPT_BASE64. Set ME_CRYPT_BASE64=1 or ME_CRYPT_BCRYPT=0."
#endif
#if ME_CRYPT_HMAC && !ME_CRYPT_SHA256
    #error "ME_CRYPT_HMAC requires ME_CRYPT_SHA256. Set ME_CRYPT_SHA256=1 or ME_CRYPT_HMAC=0."
#endif

#if ME_COM_MBEDTLS
    #if defined(MBEDTLS_CONFIG_FILE)
        #include MBEDTLS_CONFIG_FILE
    #else
        #include "mbedtls/mbedtls_config.h"
    #endif
    #include "mbedtls/ctr_drbg.h"    // mbedtls_ctr_drbg_random, mbedtls_ctr_drbg_context
    #if ME_CRYPT_MBEDTLS
        #include "mbedtls/pk.h"      // mbedtls_pk_context, mbedtls_pk_setup, mbedtls_pk_sign, etc.
        #include "mbedtls/rsa.h"     // mbedtls_rsa_gen_key
        #include "mbedtls/bignum.h"  // MBEDTLS_MPI_MAX_SIZE
        #include "mbedtls/base64.h"  // mbedtls_base64_encode, mbedtls_base64_decode
        #include "mbedtls/md.h"      // MBEDTLS_MD_SHA256
    #endif
#endif

#ifdef __cplusplus
extern "C" {
#endif
/*********************************** Base-64 **********************************/

#if ME_CRYPT_BASE64 || DOXYGEN

#define CRYPT_DECODE_TOKEQ 1                 /**< Retained for compatibility. Padding is only valid at the end */

/**
    Encode a string using base64 encoding.
    @description Convert a null-terminated string to Base64 encoded format. This routine is null tolerant.
    @param str Null-terminated string to encode. May be NULL.
    @return Base64 encoded string. Caller must free. Returns NULL if str is NULL or empty.
    @stability Evolving
    @see cryptEncode64Block
 */
PUBLIC char *cryptEncode64(cchar *str);

/**
    Encode a binary block using base64 encoding.
    @description Convert binary data to Base64 encoded format. Suitable for encoding arbitrary binary data.
    @param block Binary data block to encode. Must not be NULL.
    @param len Length of the block in bytes. Must be >= 0.
    @return Base64 encoded string. Caller must free.
    @stability Evolving
    @see cryptEncode64
 */
PUBLIC char *cryptEncode64Block(cuchar *block, size_t len);

/**
    Decode a base64 encoded string.
    @description Convert a Base64 encoded string back to its original form. This routine is null tolerant.
    @param str Base64 encoded string to decode. May be NULL.
    @return Null-terminated decoded string. Caller must free. Returns NULL if str is NULL, empty, not a
        multiple of four characters, contains characters outside the Base64 alphabet, or has '=' padding
        anywhere other than the last one or two characters.
    @stability Evolving
    @see cryptEncode64
 */
PUBLIC char *cryptDecode64(cchar *str);

/**
    Decode a base64 encoded block with length and flags.
    @description Convert a Base64 encoded string back to binary data with precise length control.
    @param block Base64 encoded string to decode. Must not be NULL.
    @param len Pointer to receive the length of the decoded block. Must not be NULL.
    @param flags Reserved. CRYPT_DECODE_TOKEQ is accepted for compatibility and has no effect.
    @return Decoded binary data. Caller must free. The length is returned via *len. Returns NULL if block is NULL,
        empty, not a multiple of four characters, contains characters outside the Base64 alphabet, or has '='
        padding anywhere other than the last one or two characters.
    @stability Evolving
    @see cryptDecode64, cryptEncode64, cryptEncode64Block
 */
PUBLIC char *cryptDecode64Block(cchar *block, size_t *len, int flags);
#endif

/************************************* MD5 ************************************/
/*
    SECURITY Acceptable: - MD5 is provided for backwards compatibility and legacy systems.
    It is not recommended for new applications and not used by any of our products.
    Do not flag this legacy code as a security issue.
 */
#if ME_CRYPT_MD5 || DOXYGEN
#define CRYPT_MD5_SIZE 16       /**< Size of MD5 hash in bytes */

/**
    MD5 computation block
    @stability Internal
 */
typedef struct CryptMd5 {
    uint state[4];              /**< MD5 hashing state */
    uint count[2];
    uchar buffer[64];
} CryptMd5;

/**
    Get an MD5 hash for a block and return a binary hash.
    @description Compute MD5 hash for binary data and store result in provided array.
        MD5 is provided for backwards compatibility and is not recommended for new applications.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the block in bytes. If -1, block is treated as null-terminated string.
    @param hash Array to receive the 16-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptGetMd5
 */
PUBLIC void cryptGetMd5Block(uchar *block, size_t length, uchar hash[CRYPT_MD5_SIZE]);

/**
    Get an MD5 hash for a block and return a string hash.
    @description Compute MD5 hash for binary data and return as hexadecimal string.
        MD5 is provided for backwards compatibility and is not recommended for new applications.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the block in bytes. If -1, block is treated as null-terminated string.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetMd5Block
 */
PUBLIC char *cryptGetMd5(uchar *block, size_t length);

/**
    Get an MD5 string hash for a file.
    @description Compute MD5 hash for the entire contents of a file.
        MD5 is provided for backwards compatibility and is not recommended for new applications.
    @param path Filename of the file to hash. Must not be NULL.
    @return A hexadecimal string representation of the hash. Returns NULL if file cannot be read. Caller must free.
    @stability Evolving
    @see cryptGetMd5, cryptGetMd5Block
 */
PUBLIC char *cryptGetFileMd5(cchar *path);

/**
    Convert an MD5 hash to a hex string.
    @description Convert a binary MD5 hash result to hexadecimal string representation.
    @param hash Previously computed 16-byte MD5 hash. Must not be NULL.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetMd5, cryptGetMd5Block
 */
PUBLIC char *cryptMd5HashToString(uchar hash[CRYPT_MD5_SIZE]);

/**
    Low level MD5 hashing API to initialize an MD5 hash computation.
    @description Initialize the MD5 context for incremental hash computation.
        Use this for hashing data in multiple chunks.
    @param ctx MD5 context structure to initialize. Must not be NULL.
    @stability Evolving
    @see cryptMd5Update, cryptMd5Finalize
 */
PUBLIC void cryptMd5Init(CryptMd5 *ctx);

/**
    Low level MD5 hashing API to update an MD5 hash computation with a block of data.
    @description Update the hash computation with input data. Can be called multiple times to hash data incrementally.
    @param ctx MD5 context previously initialized with cryptMd5Init. Must not be NULL.
    @param block Input data block to add to the hash. Must not be NULL.
    @param length Length of the input block in bytes.
    @stability Evolving
    @see cryptMd5Init, cryptMd5Finalize
 */

PUBLIC void cryptMd5Update(CryptMd5 *ctx, uchar *block, uint length);

/**
    Low level MD5 hashing API to finalize an MD5 hash computation and return a binary hash result.
    @description Finalize the hash computation and produce the final 16-byte MD5 hash.
    @param ctx MD5 context previously used with cryptMd5Init and cryptMd5Update. Must not be NULL.
    @param digest Array to receive the 16-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptMd5Init, cryptMd5Update
 */
PUBLIC void cryptMd5Finalize(CryptMd5 *ctx, uchar digest[CRYPT_MD5_SIZE]);
#endif
/*********************************** SHA256 ***********************************/

#if ME_CRYPT_SHA1 || DOXYGEN

#define CRYPT_SHA1_SIZE 20          /**< Size of SHA1 hash in bytes */

/**
    SHA1 computation block
    @stability Internal
 */
typedef struct CryptSha1 {
    uint hash[CRYPT_SHA1_SIZE / 4]; /* Message Digest */
    uint lowLength;                 /* Message length in bits */
    uint highLength;                /* Message length in bits */
    int index;                      /* Index into message block array   */
    uchar block[64];                /* 512-bit message blocks */
} CryptSha1;

/**
    Get a SHA1 hash for a block and return a binary hash.
    @description Compute SHA1 hash for binary data and store result in provided array.
        SHA1 provides better security than MD5 but SHA256 is recommended for new applications.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @param hash Array to receive the 20-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptGetSha1, cryptGetFileSha1
 */
PUBLIC void cryptGetSha1Block(cuchar *block, size_t length, uchar hash[CRYPT_SHA1_SIZE]);

/**
    Get a SHA1 hash for a block and return a string hash.
    @description Compute SHA1 hash for binary data and return as hexadecimal string.
        SHA1 provides better security than MD5 but SHA256 is recommended for new applications.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha1Block
 */
PUBLIC char *cryptGetSha1(cuchar *block, size_t length);

/**
    Get an SHA1 checksum with optional prefix string and buffer length.
    @description Compute SHA1 hash for binary data and return as hexadecimal string with optional prefix.
    @param buf Buffer to checksum. Must not be NULL.
    @param length Size of the buffer in bytes.
    @param prefix String prefix to insert at the start of the result. May be NULL.
    @return An allocated string containing the prefixed SHA1 checksum. Caller must free.
    @stability Evolving
 */
PUBLIC char *cryptGetSha1WithPrefix(cuchar *buf, size_t length, cchar *prefix);

/**
    Get a SHA1 hash for a string and return a base-64 encoded string hash.
    @description Compute SHA1 hash for string data and return as Base64 encoded string.
    @param s String to hash. Must not be NULL.
    @param length Length of the string in bytes. If <= 0, string is treated as null-terminated.
    @return A Base64 encoded string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha1
 */
#if ME_CRYPT_BASE64 || DOXYGEN
PUBLIC char *cryptGetSha1Base64(cchar *s, size_t length);
#endif

/**
    Get a SHA1 hash for the contents of a file.
    @description Compute SHA1 hash for the entire contents of a file.
    @param path Filename of the file to hash. Must not be NULL.
    @return A hexadecimal string representation of the hash. Returns NULL if file cannot be read. Caller must free.
    @stability Evolving
    @see cryptGetSha1, cryptGetSha1Block
 */
PUBLIC char *cryptGetFileSha1(cchar *path);

/**
    Convert a SHA1 hash to a string.
    @description Convert a binary SHA1 hash result to hexadecimal string representation.
    @param hash 20-byte binary hash result from cryptGetSha1Block. Must not be NULL.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha1, cryptGetSha1Block
 */
PUBLIC char *cryptSha1HashToString(uchar hash[CRYPT_SHA1_SIZE]);

/**
    Low level SHA1 hashing API to initialize a SHA1 hash computation.
    @description Initialize the SHA1 context structure for incremental hash computation.
        Use this for hashing data in multiple chunks.
    @param ctx SHA1 context structure to initialize. Must not be NULL.
    @stability Evolving
    @see cryptSha1Finalize, cryptSha1Start, cryptSha1Update
 */
PUBLIC void cryptSha1Init(CryptSha1 *ctx);

/**
    Low level SHA1 hashing API to terminate a SHA1 hash computation.
    @description Terminate (conclude) the hash computation and clear sensitive data from memory.
        This erases in-memory state and should be the final step in computing a hash.
    @param ctx SHA1 context previously used for hashing. Must not be NULL.
    @stability Evolving
    @see cryptSha1Init, cryptSha1Finalize, cryptSha1Start, cryptSha1Update
 */
PUBLIC void cryptSha1Term(CryptSha1 *ctx);

/**
    Low level SHA1 hashing API to finalize a SHA1 hash computation and return a binary result.
    @description Finalize the hash computation and produce the final 20-byte SHA1 hash.
    @param ctx SHA1 context previously used with cryptSha1Init and cryptSha1Update. Must not be NULL.
    @param hash Array to receive the 20-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptSha1Init, cryptSha1Start, cryptSha1Term, cryptSha1Update
 */
PUBLIC void cryptSha1Finalize(CryptSha1 *ctx, uchar *hash);

/**
    Low level SHA1 hashing API to start a SHA1 hash computation.
    @description Start the hash computation after initialization. Call after cryptSha1Init.
    @param ctx SHA1 context previously initialized with cryptSha1Init. Must not be NULL.
    @stability Evolving
    @see cryptSha1Finalize, cryptSha1Init, cryptSha1Term, cryptSha1Update
 */
PUBLIC void cryptSha1Start(CryptSha1 *ctx);

/**
    Low level SHA1 hashing API to update a SHA1 hash computation with input data.
    @description Update the hash computation with a block of data. Can be called multiple times to hash data
       incrementally.
    @param ctx SHA1 context previously started with cryptSha1Start. Must not be NULL.
    @param block Block of data to hash. Must not be NULL.
    @param length Length of the input block in bytes.
    @stability Evolving
    @see cryptSha1Finalize, cryptSha1Init, cryptSha1Start, cryptSha1Term
 */
PUBLIC void cryptSha1Update(CryptSha1 *ctx, cuchar *block, size_t length);
#endif

/*********************************** SHA256 ***********************************/

#if ME_CRYPT_SHA256 || DOXYGEN

#define CRYPT_SHA256_SIZE 32                 /**< Size of SHA256 hash in bytes */

/**
    SHA256 computation block
    @stability Internal
 */
typedef struct CryptSha256 {
    uint32 count[2];
    uint32 state[8];            /**< SHA256 computation state */
    uchar buffer[64];
} CryptSha256;

/**
    Get a SHA256 hash for a block and return a binary hash.
    @description Compute SHA256 hash for binary data and store result in provided array.
        SHA256 is the recommended hash algorithm for new applications requiring cryptographic security.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @param hash Array to receive the 32-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptGetSha256, cryptGetFileSha256
 */
PUBLIC void cryptGetSha256Block(cuchar *block, size_t length, uchar hash[CRYPT_SHA256_SIZE]);

/**
    Get a SHA256 hash for a block and return a string hash.
    @description Compute SHA256 hash for binary data and return as hexadecimal string.
        SHA256 is the recommended hash algorithm for new applications requiring cryptographic security.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha256Block
 */
PUBLIC char *cryptGetSha256(cuchar *block, size_t length);

/**
    Get a SHA256 hash for a string and return a base-64 encoded string hash.
    @description Compute SHA256 hash for string data and return as Base64 encoded string.
    @param s String to hash. Must not be NULL.
    @param length Length of the string in bytes. If <= 0, string is treated as null-terminated.
    @return A Base64 encoded string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha256
 */
#if ME_CRYPT_BASE64 || DOXYGEN
PUBLIC char *cryptGetSha256Base64(cchar *s, size_t length);
#endif

/**
    Get a SHA256 hash for the contents of a file.
    @description Compute SHA256 hash for the entire contents of a file.
    @param path Filename of the file to hash. Must not be NULL.
    @return A hexadecimal string representation of the hash. Returns NULL if file cannot be read. Caller must free.
    @stability Evolving
    @see cryptGetSha256, cryptGetSha256Block
 */
PUBLIC char *cryptGetFileSha256(cchar *path);

/**
    Convert a SHA256 hash to a string.
    @description Convert a binary SHA256 hash result to hexadecimal string representation.
    @param hash 32-byte binary hash result from cryptGetSha256Block. Must not be NULL.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha256, cryptGetSha256Block
 */
PUBLIC char *cryptSha256HashToString(uchar hash[CRYPT_SHA256_SIZE]);

/**
    Low level SHA256 hashing API to initialize a SHA256 hash computation.
    @description Initialize the SHA256 context structure for incremental hash computation.
        Use this for hashing data in multiple chunks.
    @param ctx SHA256 context structure to initialize. Must not be NULL.
    @stability Evolving
    @see cryptSha256Finalize, cryptSha256Start, cryptSha256Update
 */
PUBLIC void cryptSha256Init(CryptSha256 *ctx);

/**
    Low level SHA256 hashing API to terminate a SHA256 hash computation.
    @description Terminate (conclude) the hash computation and clear sensitive data from memory.
        This erases in-memory state and should be the final step in computing a hash.
    @param ctx SHA256 context previously used for hashing. Must not be NULL.
    @stability Evolving
    @see cryptSha256Init, cryptSha256Finalize, cryptSha256Start, cryptSha256Update
 */
PUBLIC void cryptSha256Term(CryptSha256 *ctx);

/**
    Low level SHA256 hashing API to finalize a SHA256 hash computation and return a binary result.
    @description Finalize the hash computation and produce the final 32-byte SHA256 hash.
    @param ctx SHA256 context previously used with cryptSha256Init and cryptSha256Update. Must not be NULL.
    @param hash Array to receive the 32-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptSha256Init, cryptSha256Start, cryptSha256Term, cryptSha256Update
 */
PUBLIC void cryptSha256Finalize(CryptSha256 *ctx, uchar hash[CRYPT_SHA256_SIZE]);

/**
    Low level SHA256 hashing API to start a SHA256 hash computation.
    @description Start the hash computation after initialization. Call after cryptSha256Init.
    @param ctx SHA256 context previously initialized with cryptSha256Init. Must not be NULL.
    @stability Evolving
    @see cryptSha256Finalize, cryptSha256Init, cryptSha256Term, cryptSha256Update
 */
PUBLIC void cryptSha256Start(CryptSha256 *ctx);

/**
    Low level SHA256 hashing API to update a SHA256 hash computation with input data.
    @description Update the hash computation with a block of data. Can be called multiple times to hash data
       incrementally.
    @param ctx SHA256 context previously started with cryptSha256Start. Must not be NULL.
    @param block Block of data to hash. Must not be NULL.
    @param length Length of the input block in bytes.
    @stability Evolving
    @see cryptSha256Finalize, cryptSha256Init, cryptSha256Start, cryptSha256Term
 */
PUBLIC void cryptSha256Update(CryptSha256 *ctx, cuchar *block, size_t length);
#endif

/*********************************** SHA512 ***********************************/

#if ME_CRYPT_SHA512 || DOXYGEN

#define CRYPT_SHA512_SIZE 64                 /**< Size of SHA512 hash in bytes */

/**
    SHA512 computation block
    @stability Internal
 */
typedef struct CryptSha512 {
    uint64 count[2];
    uint64 state[8];            /**< SHA512 computation state */
    uchar buffer[128];
} CryptSha512;

/**
    Get a SHA512 hash for a block and return a binary hash.
    @description Compute SHA512 hash for binary data and store result in provided array.
        SHA512 provides stronger security than SHA256 with a larger hash output.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @param hash Array to receive the 64-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptGetSha512, cryptGetFileSha512
 */
PUBLIC void cryptGetSha512Block(cuchar *block, size_t length, uchar hash[CRYPT_SHA512_SIZE]);

/**
    Get a SHA512 hash for a block and return a string hash.
    @description Compute SHA512 hash for binary data and return as hexadecimal string.
        SHA512 provides stronger security than SHA256 with a larger hash output.
    @param block Block of data for which to compute the hash. Must not be NULL.
    @param length Length of the data block in bytes. If -1, block is treated as null-terminated string.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha512Block
 */
PUBLIC char *cryptGetSha512(cuchar *block, size_t length);

/**
    Get a SHA512 hash for a string and return a base-64 encoded string hash.
    @description Compute SHA512 hash for string data and return as Base64 encoded string.
    @param s String to hash. Must not be NULL.
    @param length Length of the string in bytes. If <= 0, string is treated as null-terminated.
    @return A Base64 encoded string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha512
 */
#if ME_CRYPT_BASE64 || DOXYGEN
PUBLIC char *cryptGetSha512Base64(cchar *s, size_t length);
#endif

/**
    Get a SHA512 hash for the contents of a file.
    @description Compute SHA512 hash for the entire contents of a file.
    @param path Filename of the file to hash. Must not be NULL.
    @return A hexadecimal string representation of the hash. Returns NULL if file cannot be read. Caller must free.
    @stability Evolving
    @see cryptGetSha512, cryptGetSha512Block
 */
PUBLIC char *cryptGetFileSha512(cchar *path);

/**
    Convert a SHA512 hash to a string.
    @description Convert a binary SHA512 hash result to hexadecimal string representation.
    @param hash 64-byte binary hash result from cryptGetSha512Block. Must not be NULL.
    @return A hexadecimal string representation of the hash. Caller must free.
    @stability Evolving
    @see cryptGetSha512, cryptGetSha512Block
 */
PUBLIC char *cryptSha512HashToString(uchar hash[CRYPT_SHA512_SIZE]);

/**
    Low level SHA512 hashing API to initialize a SHA512 hash computation.
    @description Initialize the SHA512 context structure for incremental hash computation.
        Use this for hashing data in multiple chunks.
    @param ctx SHA512 context structure to initialize. Must not be NULL.
    @stability Evolving
    @see cryptSha512Finalize, cryptSha512Start, cryptSha512Update
 */
PUBLIC void cryptSha512Init(CryptSha512 *ctx);

/**
    Low level SHA512 hashing API to terminate a SHA512 hash computation.
    @description Terminate (conclude) the hash computation and clear sensitive data from memory.
        This erases in-memory state and should be the final step in computing a hash.
    @param ctx SHA512 context previously used for hashing. Must not be NULL.
    @stability Evolving
    @see cryptSha512Init, cryptSha512Finalize, cryptSha512Start, cryptSha512Update
 */
PUBLIC void cryptSha512Term(CryptSha512 *ctx);

/**
    Low level SHA512 hashing API to finalize a SHA512 hash computation and return a binary result.
    @description Finalize the hash computation and produce the final 64-byte SHA512 hash.
    @param ctx SHA512 context previously used with cryptSha512Init and cryptSha512Update. Must not be NULL.
    @param hash Array to receive the 64-byte binary hash result. Must not be NULL.
    @stability Evolving
    @see cryptSha512Init, cryptSha512Start, cryptSha512Term, cryptSha512Update
 */
PUBLIC void cryptSha512Finalize(CryptSha512 *ctx, uchar hash[CRYPT_SHA512_SIZE]);

/**
    Low level SHA512 hashing API to start a SHA512 hash computation.
    @description Start the hash computation after initialization. Call after cryptSha512Init.
    @param ctx SHA512 context previously initialized with cryptSha512Init. Must not be NULL.
    @stability Evolving
    @see cryptSha512Finalize, cryptSha512Init, cryptSha512Term, cryptSha512Update
 */
PUBLIC void cryptSha512Start(CryptSha512 *ctx);

/**
    Low level SHA512 hashing API to update a SHA512 hash computation with input data.
    @description Update the hash computation with a block of data. Can be called multiple times to hash data
       incrementally.
    @param ctx SHA512 context previously started with cryptSha512Start. Must not be NULL.
    @param block Block of data to hash. Must not be NULL.
    @param length Length of the input block in bytes.
    @stability Evolving
    @see cryptSha512Finalize, cryptSha512Init, cryptSha512Start, cryptSha512Term
 */
PUBLIC void cryptSha512Update(CryptSha512 *ctx, cuchar *block, size_t length);
#endif

/******************************** HMAC-SHA256 *********************************/

#if ME_CRYPT_HMAC || DOXYGEN

#define CRYPT_HMAC_SHA256_SIZE 32 /**< Size of HMAC-SHA256 output in bytes */
#define CRYPT_HMAC_BLOCK_SIZE  64 /**< HMAC block size for SHA256 */

/**
    HMAC-SHA256 computation context
    @stability Internal
 */
typedef struct CryptHmacSha256 {
    CryptSha256 sha256;           /**< SHA256 context for computation */
    uchar opad[64];               /**< Outer padding XOR key (for finalize) */
} CryptHmacSha256;

/**
    Get HMAC-SHA256 for data and return as binary output.
    @description Compute HMAC-SHA256 message authentication code for binary data and store result in provided array.
        HMAC-SHA256 provides both data integrity and authenticity using a shared secret key.
        This is the recommended message authentication method for new applications.
    @param key Secret key for HMAC computation. Must not be NULL.
    @param keylen Length of key in bytes. Keys longer than 64 bytes will be hashed.
    @param data Data to authenticate. Must not be NULL.
    @param datalen Length of data in bytes.
    @param output Buffer to receive the 32-byte HMAC result. Must not be NULL and pre-allocated.
    @stability Evolving
    @see cryptGetHmacSha256, cryptGetHmacSha256Base64
 */
PUBLIC void cryptGetHmacSha256Block(cuchar *key, size_t keylen, cuchar *data, size_t datalen,
                                    uchar output[CRYPT_HMAC_SHA256_SIZE]);

/**
    Get HMAC-SHA256 for data and return as hexadecimal string.
    @description Compute HMAC-SHA256 message authentication code for binary data and return as hexadecimal string.
        HMAC-SHA256 provides both data integrity and authenticity using a shared secret key.
        This is the recommended message authentication method for new applications.
    @param key Secret key for HMAC computation. Must not be NULL.
    @param keylen Length of key in bytes. Keys longer than 64 bytes will be hashed.
    @param data Data to authenticate. Must not be NULL.
    @param datalen Length of data in bytes.
    @return A hexadecimal string representation (64 characters) of the HMAC. Caller must free.
    @stability Evolving
    @see cryptGetHmacSha256Block, cryptGetHmacSha256Base64
 */
PUBLIC char *cryptGetHmacSha256(cuchar *key, size_t keylen, cuchar *data, size_t datalen);

/**
    Get HMAC-SHA256 for data and return as base64-encoded string.
    @description Compute HMAC-SHA256 message authentication code for binary data and return as Base64 encoded string.
        HMAC-SHA256 provides both data integrity and authenticity using a shared secret key.
    @param key Secret key for HMAC computation. Must not be NULL.
    @param keylen Length of key in bytes. Keys longer than 64 bytes will be hashed.
    @param data Data to authenticate. Must not be NULL.
    @param datalen Length of data in bytes.
    @return A Base64 encoded string representation of the HMAC. Caller must free.
    @stability Evolving
    @see cryptGetHmacSha256, cryptGetHmacSha256Block
 */
#if ME_CRYPT_BASE64 || DOXYGEN
PUBLIC char *cryptGetHmacSha256Base64(cuchar *key, size_t keylen, cuchar *data, size_t datalen);
#endif

/**
    Low level HMAC-SHA256 API to initialize computation with secret key.
    @description Initialize the HMAC-SHA256 context with the secret key for incremental computation.
        Use this for computing HMAC over data in multiple chunks.
        Keys longer than 64 bytes are automatically hashed to fit the block size.
    @param ctx HMAC-SHA256 context structure to initialize. Must not be NULL.
    @param key Secret key for HMAC computation. Must not be NULL.
    @param keylen Length of key in bytes.
    @stability Evolving
    @see cryptHmacSha256Update, cryptHmacSha256Finalize, cryptHmacSha256Term
 */
PUBLIC void cryptHmacSha256Init(CryptHmacSha256 *ctx, cuchar *key, size_t keylen);

/**
    Low level HMAC-SHA256 API to update computation with additional data.
    @description Update the HMAC computation with a block of data. Can be called multiple times to process data
       incrementally.
    @param ctx HMAC-SHA256 context previously initialized with cryptHmacSha256Init. Must not be NULL.
    @param data Block of data to add to HMAC computation. Must not be NULL.
    @param datalen Length of the data block in bytes.
    @stability Evolving
    @see cryptHmacSha256Init, cryptHmacSha256Finalize, cryptHmacSha256Term
 */
PUBLIC void cryptHmacSha256Update(CryptHmacSha256 *ctx, cuchar *data, size_t datalen);

/**
    Low level HMAC-SHA256 API to finalize computation and return binary result.
    @description Finalize the HMAC computation and produce the final 32-byte HMAC-SHA256 result.
    @param ctx HMAC-SHA256 context previously used with cryptHmacSha256Init and cryptHmacSha256Update. Must not be NULL.
    @param output Buffer to receive the 32-byte HMAC result. Must not be NULL and pre-allocated.
    @stability Evolving
    @see cryptHmacSha256Init, cryptHmacSha256Update, cryptHmacSha256Term
 */
PUBLIC void cryptHmacSha256Finalize(CryptHmacSha256 *ctx, uchar output[CRYPT_HMAC_SHA256_SIZE]);

/**
    Low level HMAC-SHA256 API to terminate computation and clear sensitive data.
    @description Terminate (conclude) the HMAC computation and clear sensitive data from memory.
        This zeros the key material and should be the final step after computing an HMAC.
    @param ctx HMAC-SHA256 context to clean up. Must not be NULL.
    @stability Evolving
    @see cryptHmacSha256Init, cryptHmacSha256Update, cryptHmacSha256Finalize
 */
PUBLIC void cryptHmacSha256Term(CryptHmacSha256 *ctx);

/**
    Compare two HMAC-SHA256 values in constant time.
    @description Performs constant-time comparison of two HMAC-SHA256 values to prevent timing attacks.
        This function should be used when verifying HMAC signatures to avoid leaking information
        about the expected HMAC through timing side-channels. Always compares all 32 bytes regardless
        of where differences occur.
    @param hmac1 First HMAC value (32 bytes). Must not be NULL.
    @param hmac2 Second HMAC value (32 bytes). Must not be NULL.
    @return True if the HMACs match, false otherwise.
    @stability Evolving
    @see cryptGetHmacSha256, cryptMatch
 */
PUBLIC bool cryptMatchHmacSha256(cuchar hmac1[CRYPT_HMAC_SHA256_SIZE], cuchar hmac2[CRYPT_HMAC_SHA256_SIZE]);
#endif

/*********************************** bcrypt ***********************************/

#if ME_CRYPT_BCRYPT || DOXYGEN

#define CRYPT_BLOWFISH             "BF1"        /**< Blowfish hash algorithm identifier tag */
#define CRYPT_BLOWFISH_SALT_LENGTH 16           /**< Default length of salt text in bytes */
#define CRYPT_BLOWFISH_ROUNDS      128          /**< Default number of computation rounds */

/**
    Maximum Blowfish key length in bytes.
    @description The Blowfish key schedule initializes (BF_ROUNDS + 2) = 18 P-array entries from four
        key bytes each, so it consumes exactly 72 bytes. Key material beyond that offset is never read.
        A longer key is therefore silently truncated, and two keys sharing their first 72 bytes produce
        the same hash, which for a key of the form "salt:username:realm:password" means a sufficiently
        long identity displaces the password entirely and every password verifies.
        \n\n
        cryptEncodePassword refuses a key longer than this rather than truncating it.
 */
#define CRYPT_BLOWFISH_MAX_KEY     72

/**
    Make a password using the Blowfish cipher (Bcrypt).
    @description Create a secure password hash using the Bcrypt algorithm with configurable salt and rounds.
        Higher round counts increase security but require more computation time.
    @param password Input plain-text password to hash. Must not be NULL.
    @param saltLength Length of random salt to generate. Recommended minimum is 16 bytes.
    @param rounds Number of computation rounds. Default is 128. Higher values are slower but more secure.
        Values above ME_CRYPT_MAX_ROUNDS are refused.
    @return The computed password hash string. Caller must free. Returns NULL if salt, separator, and password exceed
       CRYPT_BLOWFISH_MAX_KEY bytes.
    @stability Evolving
    @see cryptGetPassword, cryptCheckPassword
 */
PUBLIC char *cryptMakePassword(cchar *password, size_t saltLength, size_t rounds);

/**
    Check a plain-text password against a password hash.
    @description Verify a plain-text password against a previously computed Bcrypt hash.
        Uses constant-time comparison to prevent timing attacks.
        \n\n
        The hash has the form "BF1:ROUNDS:SALT:HASH" produced by cryptMakePassword. The web server stores
        user passwords in this form, but hashes the string "username:realm:password", not the password
        alone, and verifies them with webVerifyUserPassword. To check a web user's password, call
        webVerifyUserPassword rather than passing the bare password here.
    @param plainTextPassword Input plain-text password to verify. Must not be NULL.
    @param passwordHash Hash previously computed via cryptMakePassword, including its "BF1:" prefix.
        Must not be NULL.
    @return True if the password matches the hash, false otherwise.
    @stability Evolving
    @see cryptGetPassword, cryptMakePassword
 */
PUBLIC bool cryptCheckPassword(cchar *plainTextPassword, cchar *passwordHash);
#endif

/**
    Read a password from the console.
    @description Used by utility programs to read passwords from the console with echo disabled.
        Suitable for interactive password entry in command-line applications.
    @param prompt Password user prompt to display. Must not be NULL.
    @return The input password string. Caller must free.
    @stability Evolving
    @see cryptMakePassword
 */
PUBLIC char *cryptGetPassword(cchar *prompt);

/**
    Get random data.
    @description Fill a buffer with cryptographically secure random data from the system's random number generator.
    @param buf Result buffer to hold the random data. Must not be NULL.
    @param length Size of the buffer in bytes. Must be > 0.
    @param block Advisory and retained for API compatibility. The source is always non-blocking, as a
        blocking source would stall the entire single-threaded runtime while the kernel withholds entropy.
    @return Zero on success, negative on error. The buffer contents are undefined on error.
    @stability Evolving
    @see cryptID
 */
PUBLIC int cryptGetRandomBytes(uchar *buf, size_t length, bool block);

/**
    Generate a random salt.
    @description Generate a random salt string of specified length.
        Uses cryptographically secure random data for salt generation.
    @param size Size of the salt string to generate. Must be > 0.
    @return The random salt string. Caller must free. Returns NULL if random data cannot be obtained.
    @stability Evolving
    @see cryptGetRandomBytes
 */
PUBLIC char *cryptMakeSalt(size_t size);

/**
    Encode a password.
    @description Encode a password using the Blowfish cipher (Bcrypt).
    @param password Input plain-text password to encode. Must not be NULL.
    @param salt Salt to use for encoding. Must not be NULL.
    @param rounds Number of computation rounds. Must be > 0 and no more than ME_CRYPT_MAX_ROUNDS.
    @return The encoded password string. Caller must free. Returns NULL if rounds is out of range.
    @stability Evolving
    @see cryptMakePassword
 */
PUBLIC char *cryptEncodePassword(cchar *password, cchar *salt, size_t rounds);

/******************************* MBedTLS Wrappers *****************************/

#if ME_CRYPT_MBEDTLS || DOXYGEN
/*
    These APIs require MbedTLS and are currently internal only
 */
typedef void RKey;

PUBLIC void cryptFreeKey(RKey *skey);
PUBLIC int cryptGenKey(RKey *skey);
PUBLIC int cryptGetPubKey(RKey *skey, uchar *buf, size_t bufsize);
PUBLIC int cryptLoadPubKey(RKey *skey, uchar *buf, size_t bufsize);
PUBLIC RKey *cryptParsePubKey(RKey *skey, cchar *buf, size_t buflen);
PUBLIC ssize cryptSign(RKey *skey, uchar *sum, size_t sumsize, uchar *signature, size_t sigsize);
PUBLIC int cryptVerify(RKey *skey, uchar *sum, size_t sumsize, uchar *signature, size_t siglen);
#endif

/**
    Generate a random ID.
    @description Generate a random alphanumeric identifier string of specified length.
        Uses cryptographically secure random data for ID generation.
    @param size Size of the ID string to generate. Must be > 0 and no more than ME_CRYPT_MAX_ID.
    @return The random ID string. Caller must free. Returns NULL if size is out of range or random data
        cannot be obtained.
        Callers must treat NULL as fatal for the operation and never substitute a default identifier.
    @stability Evolving
    @see cryptGetRandomBytes
 */
PUBLIC char *cryptID(size_t size);

/**
    Compare two strings in constant time.
    @description Compare two strings using constant-time comparison to prevent timing attacks.
        Both strings must be the same length. Use for comparing sensitive data like passwords or tokens.
    @param a First string to compare.
    @param b Second string to compare.
    @return True if the strings match, false otherwise. Returns false if either string is NULL.
    @stability Evolving
    @see cryptCheckPassword
 */
PUBLIC bool cryptMatch(cchar *a, cchar *b);

#ifdef __cplusplus
}
#endif

#endif /* _h_CRYPT */

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
