// lets the compiler check the arguments of printf-like functions
#ifndef PRINTF_CHECK_H
#define PRINTF_CHECK_H

#if defined( __MINGW32__ )
	#define PRINTF_CHECK( x )	__attribute__(( format( gnu_printf, x, x + 1 )))
#elif defined( __GNUC__ )
	#define PRINTF_CHECK( x )	__attribute__(( format( printf, x, x + 1 )))
#else
	#define PRINTF_CHECK( x )
#endif

#endif // PRINTF_CHECK_H
