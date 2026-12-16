#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* PNG encoder: the cellPngEnc library (pngenc/pngenc.h).  NIDs from the
   cellPngEnc* names. */
EXPORT(pngEncQueryAttr, 0x496cfcd0);            /* cellPngEncQueryAttr */
EXPORT(pngEncOpen, 0x19256dc5);                 /* cellPngEncOpen */
EXPORT(pngEncOpenEx, 0xc82558ce);               /* cellPngEncOpenEx */
EXPORT(pngEncClose, 0x117cd726);                /* cellPngEncClose */
EXPORT(pngEncWaitForInput, 0x662bd637);         /* cellPngEncWaitForInput */
EXPORT(pngEncEncodePicture, 0x5b546ca4);        /* cellPngEncEncodePicture */
EXPORT(pngEncWaitForOutput, 0x90ef2963);        /* cellPngEncWaitForOutput */
EXPORT(pngEncGetStreamInfo, 0x585269bc);        /* cellPngEncGetStreamInfo */
EXPORT(pngEncReset, 0x6ac91de3);                /* cellPngEncReset */

#endif
