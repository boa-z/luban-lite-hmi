#pragma once
#include <rtdevice.h>
#include <time.h>
rt_err_t set_timestamp(time_t timestamp);
rt_err_t get_timestamp(time_t *timestamp);
