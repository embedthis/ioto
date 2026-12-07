#ifndef __ARCH_COMMON_COMMON_DEFS_H
#define __ARCH_COMMON_COMMON_DEFS_H

#ifndef SETUP_FRAME
# define SETUP_FRAME(__proc)
#endif

#ifndef PUSH_FRAME
# define PUSH_FRAME(__proc)
#endif

#ifndef POP_FRAME
# define POP_FRAME(__proc)
#endif

#ifndef ENT
# define ENT(__proc)
#endif

#ifndef TYPE
# ifdef __clang__
#  define TYPE(__proc) // .type not supported
# else
#  define TYPE(__proc) .type __proc, @function;
#endif
#endif

#ifndef PROC_NAME
# ifdef __MACH__
#  define PROC_NAME(__proc) _ ## __proc
# else
#  define PROC_NAME(__proc) __proc
# endif
#endif

/*
    x86_64 indirect branch tracking landing pad, emitted only when the toolchain builds with
    -fcf-protection so this object can claim the IBT property. See uctxAssembly.S.
 */
#if defined(__ELF__) && defined(__x86_64__) && defined(__CET__) && (__CET__ & 1)
# define UCTX_LANDING endbr64;
#else
# define UCTX_LANDING
#endif

#define FUNC(__proc)            \
        .global PROC_NAME(__proc);  \
    .align  2;                  \
        TYPE(__proc)                \
        ENT(__proc)                 \
        PROC_NAME(__proc) :              \
            UCTX_LANDING            \
            SETUP_FRAME(__proc)
#ifdef __clang__
#define END(__proc)
#else
//	Removed .end to allow multiple compilation units
// .end	__proc;
#define END(__proc)             \
        .size __proc, .- __proc;
#endif

#ifdef EXPORT_UNPREFIXED
#define ALIAS(__alias, __real)  \
        .weak __alias;            \
        __alias = __real;
#else
#define ALIAS(...)
#endif

#define REG_OFFSET(__reg) (MCONTEXT_GREGS + ((__reg) * REG_SZ))

#endif