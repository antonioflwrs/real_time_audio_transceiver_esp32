#ifndef _fir_filter_H_
#define _fir_filter_H_

#include "esp_err.h"
#include <sys/time.h>

#include "freertos/ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SAMPLE_RATE     (11025U)

extern RingbufHandle_t audio_rx_ring_buf;
extern RingbufHandle_t audio_tx_ring_buf;

esp_err_t audio_task_init();
void beep(int freq_beep, int tiempo_ms);
void beep_confirmacion();

#ifdef __cplusplus
}
#endif

#endif
