#pragma once
#include <stdatomic.h>


void init_buzzer(void);

void music_play_task(void *pvParameter);

/// To acknowledge the alarm buzzer
extern atomic_bool acknowledge;
