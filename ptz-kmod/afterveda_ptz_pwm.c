#include "afterveda_ptz.h"

static int afterveda_ptz_mdeg_to_deg(int mdeg)
{
	return DIV_ROUND_CLOSEST(mdeg, AFTERVEDA_PTZ_MDEG_PER_DEG);
}

static u64 afterveda_ptz_angle_to_duty_ns(int angle)
{
	return AFTERVEDA_PTZ_PULSE_MIN_NS +
		(u64)(AFTERVEDA_PTZ_PULSE_MAX_NS - AFTERVEDA_PTZ_PULSE_MIN_NS) * angle / 180;
}

static int afterveda_ptz_apply_pwm(struct pwm_device *pwm, int angle)
{
	struct pwm_state state;

	pwm_init_state(pwm, &state);
	state.period = AFTERVEDA_PTZ_PERIOD_NS;
	state.duty_cycle = afterveda_ptz_angle_to_duty_ns(angle);
	state.enabled = true;

	return pwm_apply_might_sleep(pwm, &state);
}

int afterveda_ptz_apply_position_locked(struct afterveda_ptz *ptz)
{
	int ret;
	int pan = afterveda_ptz_pan_degrees(ptz);
	int tilt = afterveda_ptz_tilt_degrees(ptz);

	ret = afterveda_ptz_apply_pwm(ptz->pan_pwm, pan);
	if (ret)
		return ret;

	return afterveda_ptz_apply_pwm(ptz->tilt_pwm, tilt);
}

void afterveda_ptz_init_position(struct afterveda_ptz *ptz)
{
	ptz->pan_mdeg = AFTERVEDA_PTZ_DEFAULT_PAN * AFTERVEDA_PTZ_MDEG_PER_DEG;
	ptz->tilt_mdeg = AFTERVEDA_PTZ_DEFAULT_TILT * AFTERVEDA_PTZ_MDEG_PER_DEG;
}

int afterveda_ptz_pan_degrees(const struct afterveda_ptz *ptz)
{
	return afterveda_ptz_mdeg_to_deg(ptz->pan_mdeg);
}

int afterveda_ptz_tilt_degrees(const struct afterveda_ptz *ptz)
{
	return afterveda_ptz_mdeg_to_deg(ptz->tilt_mdeg);
}
