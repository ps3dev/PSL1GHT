#ifndef __GEMSAMPLE_H__
#define __GEMSAMPLE_H__

#include <ppu-types.h>

/* camera.c */
int initCamera (void);
int readCamera (void);
void endCamera (void);
void displayCameraFrame (s32 posx, s32 posy);

/* gem.c */
int initGem (void);
void readGem (void);
void getImageState (void);
int endGem (void);

/* rsxutil.c */
int startScreen (void);
void endScreen (void);

#endif /* __GEMSAMPLE_H__ */
