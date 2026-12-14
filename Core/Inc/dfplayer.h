// dfplayer.h
#ifndef dfplayer_h
#define dfplayer_h

#include <stdint.h> // To be removed

void DFPlayer_init(void);
void DFPlayer_play(uint16_t filenum);
void DFPlayer_stop(void);
void DFPlayer_setVolume(uint8_t volume);
void DFPlayer_reset(void);
void DFPlayer_playFolder(uint8_t folder, uint8_t track);

#endif 
