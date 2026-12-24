#ifndef __EXPORTS_H__
#define __EXPORTS_H__

EXPORT(audioInit, 0x0b168f92);
EXPORT(audioPortClose, 0x4129fe2d);
EXPORT(audioPortStop, 0x5b1e2c73);
EXPORT(audioGetPortConfig, 0x74a66af0);
EXPORT(audioPortStart, 0x89be28f2);
EXPORT(audioQuit, 0xca5ac370);
EXPORT(audioPortOpen, 0xcd7bc431);
EXPORT(audioSetPortLevel, 0x56dfe179);
EXPORT(audioCreateNotifyEventQueue, 0x04af134e);
EXPORT(audioMiscSetAccessoryVolume, 0x31211f6b);
EXPORT(audioSetNotifyEventQueue, 0x377e0cd9);
EXPORT(audioGetPortTimestamp, 0x4109d08c);
EXPORT(audioAdd2chData, 0x9e4b1db8);
EXPORT(audioAddData, 0xdab029aa);
EXPORT(audioGetPortBlockTag, 0xe4046afe);
EXPORT(audioRemoveNotifyEventQueue, 0xff3626fd);
EXPORT(audioAdd6chData, 0x832df17e);
EXPORT(audioCreateNotifyEventQueueEx, 0xa4c9ba65);
EXPORT(audioSetNotifyEventQueueEx, 0xb56ef5a1);
EXPORT(audioRemoveNotifyEventQueueEx, 0x2b9bd9ad);
EXPORT(audioSendAck, 0x17d1213b);
EXPORT(audioSetPersonalDevice, 0x5676f81c);
EXPORT(audioUnsetPersonalDevice, 0x28bc1409);

#endif
