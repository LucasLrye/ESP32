#pragma once


// Hour and minutes of the alarm --> good way is to use a struct but flemme
extern int *hours;
extern int *minutes;

void initialize_time_variables(void);

void update_time(int new_hours, int new_minutes);


void alarm_task(void *pvParameters);
