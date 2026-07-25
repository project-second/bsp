#include "afterveda_ptz.h"

#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/workqueue.h>

static int afterveda_ptz_clamp(int value, int min, int max)
{
	if (value < min)
		return min;
	if (value > max)
		return max;
	return value;
}

static int afterveda_ptz_clamp_mdeg(int value, int min_deg, int max_deg)
{
	return afterveda_ptz_clamp(value,
				   min_deg * AFTERVEDA_PTZ_MDEG_PER_DEG,
				   max_deg * AFTERVEDA_PTZ_MDEG_PER_DEG);
}

static void afterveda_ptz_queue_motion(struct afterveda_ptz *ptz)
{
	schedule_delayed_work(&ptz->motion_work,
			      msecs_to_jiffies(AFTERVEDA_PTZ_MOTION_INTERVAL_MS));
}

static const char *afterveda_ptz_find_arg(const char *command, const char *key)
{
	const char *arg = command;
	size_t key_len = strlen(key);

	while ((arg = strstr(arg, key))) {
		if (arg == command || isspace(arg[-1]))
			return arg;
		arg += key_len;
	}

	return NULL;
}

static int afterveda_ptz_parse_int_arg(const char *command, const char *key,
				       int *value)
{
	const char *arg = afterveda_ptz_find_arg(command, key);
	char token[16];
	size_t len = 0;

	if (!arg)
		return -ENOENT;

	arg += strlen(key);
	while (arg[len] && arg[len] != ' ' && arg[len] != '\t' &&
	       arg[len] != '\n' && arg[len] != '\r') {
		if (len == sizeof(token) - 1)
			return -EINVAL;
		token[len] = arg[len];
		len++;
	}

	if (!len)
		return -EINVAL;

	token[len] = '\0';
	return kstrtoint(token, 10, value);
}

static int afterveda_ptz_set_position_locked(struct afterveda_ptz *ptz,
					     const char *command)
{
	int pan;
	int tilt;
	int ret;
	bool have_pan;
	bool have_tilt;

	ret = afterveda_ptz_parse_int_arg(command, "pan=", &pan);
	have_pan = ret != -ENOENT;
	if (ret && ret != -ENOENT)
		return ret;

	ret = afterveda_ptz_parse_int_arg(command, "tilt=", &tilt);
	have_tilt = ret != -ENOENT;
	if (ret && ret != -ENOENT)
		return ret;

	if (!have_pan || !have_tilt)
		return -EINVAL;

	ptz->pan_speed_mdeg_s = 0;
	ptz->tilt_speed_mdeg_s = 0;
	cancel_delayed_work(&ptz->motion_work);

	pan = afterveda_ptz_clamp(pan, AFTERVEDA_PTZ_PAN_MIN,
				 AFTERVEDA_PTZ_PAN_MAX);
	tilt = afterveda_ptz_clamp(tilt, AFTERVEDA_PTZ_TILT_MIN,
				  AFTERVEDA_PTZ_TILT_MAX);
	ptz->pan_mdeg = pan * AFTERVEDA_PTZ_MDEG_PER_DEG;
	ptz->tilt_mdeg = tilt * AFTERVEDA_PTZ_MDEG_PER_DEG;

	return afterveda_ptz_apply_position_locked(ptz);
}

static int afterveda_ptz_set_speed_locked(struct afterveda_ptz *ptz,
					  const char *command)
{
	int pan_speed;
	int tilt_speed;
	int ret;
	bool have_pan_speed;
	bool have_tilt_speed;

	ret = afterveda_ptz_parse_int_arg(command, "pan_speed=", &pan_speed);
	have_pan_speed = ret != -ENOENT;
	if (ret && ret != -ENOENT)
		return ret;

	ret = afterveda_ptz_parse_int_arg(command, "tilt_speed=", &tilt_speed);
	have_tilt_speed = ret != -ENOENT;
	if (ret && ret != -ENOENT)
		return ret;

	if (!have_pan_speed || !have_tilt_speed)
		return -EINVAL;

	pan_speed = afterveda_ptz_clamp(pan_speed, -AFTERVEDA_PTZ_SPEED_MAX,
				       AFTERVEDA_PTZ_SPEED_MAX);
	tilt_speed = afterveda_ptz_clamp(tilt_speed, -AFTERVEDA_PTZ_SPEED_MAX,
					AFTERVEDA_PTZ_SPEED_MAX);
	ptz->pan_speed_mdeg_s = pan_speed * AFTERVEDA_PTZ_MDEG_PER_DEG;
	ptz->tilt_speed_mdeg_s = tilt_speed * AFTERVEDA_PTZ_MDEG_PER_DEG;

	if (!ptz->pan_speed_mdeg_s && !ptz->tilt_speed_mdeg_s) {
		afterveda_ptz_stop_motion(ptz);
		return 0;
	}

	afterveda_ptz_queue_motion(ptz);
	return 0;
}

void afterveda_ptz_stop_motion(struct afterveda_ptz *ptz)
{
	ptz->pan_speed_mdeg_s = 0;
	ptz->tilt_speed_mdeg_s = 0;
	cancel_delayed_work(&ptz->motion_work);
}

static void afterveda_ptz_motion_work(struct work_struct *work)
{
	struct afterveda_ptz *ptz =
		container_of(to_delayed_work(work), struct afterveda_ptz, motion_work);
	int ret;
	bool moving;

	mutex_lock(&ptz->lock);
	moving = ptz->pan_speed_mdeg_s || ptz->tilt_speed_mdeg_s;
	if (!moving)
		goto out_unlock;

	ptz->pan_mdeg = afterveda_ptz_clamp_mdeg(
		ptz->pan_mdeg + ptz->pan_speed_mdeg_s *
				       AFTERVEDA_PTZ_MOTION_INTERVAL_MS / 1000,
		AFTERVEDA_PTZ_PAN_MIN, AFTERVEDA_PTZ_PAN_MAX);
	ptz->tilt_mdeg = afterveda_ptz_clamp_mdeg(
		ptz->tilt_mdeg + ptz->tilt_speed_mdeg_s *
					AFTERVEDA_PTZ_MOTION_INTERVAL_MS / 1000,
		AFTERVEDA_PTZ_TILT_MIN, AFTERVEDA_PTZ_TILT_MAX);

	if ((ptz->pan_mdeg == AFTERVEDA_PTZ_PAN_MIN * AFTERVEDA_PTZ_MDEG_PER_DEG &&
	     ptz->pan_speed_mdeg_s < 0) ||
	    (ptz->pan_mdeg == AFTERVEDA_PTZ_PAN_MAX * AFTERVEDA_PTZ_MDEG_PER_DEG &&
	     ptz->pan_speed_mdeg_s > 0))
		ptz->pan_speed_mdeg_s = 0;
	if ((ptz->tilt_mdeg == AFTERVEDA_PTZ_TILT_MIN * AFTERVEDA_PTZ_MDEG_PER_DEG &&
	     ptz->tilt_speed_mdeg_s < 0) ||
	    (ptz->tilt_mdeg == AFTERVEDA_PTZ_TILT_MAX * AFTERVEDA_PTZ_MDEG_PER_DEG &&
	     ptz->tilt_speed_mdeg_s > 0))
		ptz->tilt_speed_mdeg_s = 0;

	ret = afterveda_ptz_apply_position_locked(ptz);
	if (ret)
		dev_warn_ratelimited(ptz->dev, "failed to apply PTZ motion: %d\n", ret);

	if (ptz->pan_speed_mdeg_s || ptz->tilt_speed_mdeg_s)
		afterveda_ptz_queue_motion(ptz);

out_unlock:
	mutex_unlock(&ptz->lock);
}

void afterveda_ptz_init_motion(struct afterveda_ptz *ptz)
{
	INIT_DELAYED_WORK(&ptz->motion_work, afterveda_ptz_motion_work);
	ptz->pan_speed_mdeg_s = 0;
	ptz->tilt_speed_mdeg_s = 0;
}

int afterveda_ptz_run_command_locked(struct afterveda_ptz *ptz, const char *command)
{
	if (sysfs_streq(command, "stop") || sysfs_streq(command, "STOP")) {
		afterveda_ptz_stop_motion(ptz);
		return 0;
	}

	if (afterveda_ptz_find_arg(command, "pan_speed=") &&
	    afterveda_ptz_find_arg(command, "tilt_speed="))
		return afterveda_ptz_set_speed_locked(ptz, command);

	if (afterveda_ptz_find_arg(command, "pan=") &&
	    afterveda_ptz_find_arg(command, "tilt="))
		return afterveda_ptz_set_position_locked(ptz, command);

	return -EINVAL;
}
