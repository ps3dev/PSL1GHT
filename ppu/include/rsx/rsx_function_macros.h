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
              "ctr", "lr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7",
              "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7",
              "fr8", "fr9", "fr10", "fr11", "fr12", "fr13",
              "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "v9",
              "v10", "v11", "v12", "v13", "v14", "v15", "v16", "v17", "v18", "v19",
              "vrsave", "memory"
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
