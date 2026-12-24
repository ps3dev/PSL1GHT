#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* video output */
EXPORT(videoGetGamma, 0x655a0364);
EXPORT(videoSetGamma, 0xc7020f62);
EXPORT(videoGetScreenSize, 0xfaa275a4);
EXPORT(videoConvertCursorColor, 0x4ec8c141);
EXPORT(videoSetCopyControl, 0x1a324e03);

/* audio output devices */
EXPORT(audioOutGetDeviceInfo2, 0x18d0ada6);
EXPORT(audioOutGetAvailableDeviceInfo, 0xc3273d9b);
EXPORT(audioOutSetDeviceMode, 0xe4645af8);
EXPORT(audioOutRegisterDevice, 0xc7087631);
EXPORT(audioOutUnregisterDevice, 0x0bddef7d);

/* audio input devices */
EXPORT(audioInGetDeviceInfo, 0x3d5730ce);
EXPORT(audioInGetAvailableDeviceInfo, 0x65bf9ea3);
EXPORT(audioInSetDeviceMode, 0xeb6c50fb);
EXPORT(audioInRegisterDevice, 0xeb6fcff1);
EXPORT(audioInUnregisterDevice, 0xfa6bcc17);

#endif
