#pragma once

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/pwm.h>
#include <linux/workqueue.h>

#define AFTERVEDA_PTZ_DEVICE_NAME "afterveda_ptz"
#define AFTERVEDA_PTZ_COMPATIBLE "afterveda,ptz-pwm"

#define AFTERVEDA_PTZ_DEFAULT_PAN 90
#define AFTERVEDA_PTZ_DEFAULT_TILT 45

#define AFTERVEDA_PTZ_PAN_MIN 30
#define AFTERVEDA_PTZ_PAN_MAX 150
#define AFTERVEDA_PTZ_TILT_MIN 0
#define AFTERVEDA_PTZ_TILT_MAX 160

#define AFTERVEDA_PTZ_SPEED_MAX 120

#define AFTERVEDA_PTZ_MDEG_PER_DEG 1000

#define AFTERVEDA_PTZ_PERIOD_NS 20000000
#define AFTERVEDA_PTZ_PULSE_MIN_NS 500000
#define AFTERVEDA_PTZ_PULSE_MAX_NS 2500000
#define AFTERVEDA_PTZ_MOTION_INTERVAL_MS 100

struct afterveda_ptz {
	struct device *dev;
	struct pwm_device *pan_pwm;
	struct pwm_device *tilt_pwm;
	struct delayed_work motion_work;
	struct mutex lock;
	dev_t devt;
	struct cdev cdev;
	struct class *class;
	struct device *cdev_device;
	int pan_mdeg;
	int tilt_mdeg;
	int pan_speed_mdeg_s;
	int tilt_speed_mdeg_s;
};

int afterveda_ptz_apply_position_locked(struct afterveda_ptz *ptz);
int afterveda_ptz_run_command_locked(struct afterveda_ptz *ptz, const char *command);
void afterveda_ptz_init_position(struct afterveda_ptz *ptz);
void afterveda_ptz_init_motion(struct afterveda_ptz *ptz);
void afterveda_ptz_stop_motion(struct afterveda_ptz *ptz);
int afterveda_ptz_pan_degrees(const struct afterveda_ptz *ptz);
int afterveda_ptz_tilt_degrees(const struct afterveda_ptz *ptz);

int afterveda_ptz_create_char_device(struct afterveda_ptz *ptz);
void afterveda_ptz_destroy_char_device(struct afterveda_ptz *ptz);
