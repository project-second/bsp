#include "afterveda_ptz.h"

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/string.h>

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

static int afterveda_ptz_parse_int_arg(const char *command, const char *key,
				       int *value)
{
	const char *arg = strstr(command, key);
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

	ptz->pan_mdeg = afterveda_ptz_clamp_mdeg(pan * AFTERVEDA_PTZ_MDEG_PER_DEG,
						 AFTERVEDA_PTZ_PAN_MIN,
						 AFTERVEDA_PTZ_PAN_MAX);
	ptz->tilt_mdeg = afterveda_ptz_clamp_mdeg(tilt * AFTERVEDA_PTZ_MDEG_PER_DEG,
						  AFTERVEDA_PTZ_TILT_MIN,
						  AFTERVEDA_PTZ_TILT_MAX);

	return afterveda_ptz_apply_position_locked(ptz);
}

int afterveda_ptz_run_command_locked(struct afterveda_ptz *ptz, const char *command)
{
	if (strstr(command, "pan=") && strstr(command, "tilt="))
		return afterveda_ptz_set_position_locked(ptz, command);

	return -EINVAL;
}
