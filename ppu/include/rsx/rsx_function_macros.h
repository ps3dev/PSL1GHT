#ifdef RSX_FUNCTION_MACROS

#if RSX_UNSAFE
	#define RSX_FUNC(func)				rsx##func##Unsafe
#else
	#define RSX_FUNC(func)				rsx##func
#endif

#if RSX_INTERNAL

#if RSX_UNSAFE
	#define RSX_FUNC_INTERNAL(func)		__rsx##func##Unsafe
	#define RSX_CONTEXT_CURRENT_BEGIN(count) do {} while(0)	
#else
	s32 __attribute__((noinline)) rsxContextCallback(gcmContextData *context,u32 count)
	{
		register u64 arg_context asm("r3") = (u64)context;
		register u64 arg_count asm("r4") = count;
		__asm__ __volatile__ (
            "stdu	1,-128(1)\n"
            "mr		31,2\n"
            "lwz	0,0(%2)\n"
            "lwz	2,4(%2)\n"
            "mtctr	0\n"
            "bctrl\n"
            "mr		2,31\n"
            "addi	1,1,128\n"
            : "+r"(arg_context), "+r"(arg_count)
            : "b"(context->callback)
            : "r0", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r31",
              "ctr", "lr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7", "memory"
		);
		return (s32)arg_context;
	}
	
	#define RSX_FUNC_INTERNAL(func)		__rsx##func
	#define RSX_CONTEXT_CURRENT_BEGIN(count) do { \
		if((context->current + (count)) > context->end) { \
			if(rsxContextCallback(context,(count))!=0) return; \
		} \
	} while(0)
#endif

#endif

#endif

#ifndef RSX_FUNCTION_MACROS
#undef RSX_CONTEXT_CURRENT_BEGIN
#undef RSX_FUNC
#undef RSX_FUNC_INTERNAL
#endif
