// Included in copies for other computers: ask for the long-standing versions of these functions, so older Linux systems can run them
#if defined(__linux__) && defined(__x86_64__)
__asm__(".symver log10f,log10f@GLIBC_2.2.5");
__asm__(".symver atan2f,atan2f@GLIBC_2.2.5");
__asm__(".symver asinf,asinf@GLIBC_2.2.5");
__asm__(".symver acosf,acosf@GLIBC_2.2.5");
#endif
