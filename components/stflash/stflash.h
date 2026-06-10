#ifdef __cplusplus
extern "C" {
#endif

#ifndef STFLASH_H
#define STFLASH_H

typedef struct {
    //Operative
    uint16_t amplitude;
    uint16_t frequency;
    uint16_t sample_rate;
    uint8_t pga;    
    float inter1;
    float inter2;
    float inter3;
    float inter4;  
} main_config;

void config_load(main_config *config);
void config_store(main_config *config);

#endif // ifdef STFLASH_H

#ifdef __cplusplus
}
#endif
