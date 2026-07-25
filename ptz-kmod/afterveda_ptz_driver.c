#include "afterveda_ptz.h"

#include <linux/errno.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

static struct afterveda_ptz *g_ptz;

static int afterveda_ptz_probe(struct platform_device *pdev)
{
	struct afterveda_ptz *ptz;
	int ret;

	if (g_ptz)
		return -EBUSY;

	ptz = devm_kzalloc(&pdev->dev, sizeof(*ptz), GFP_KERNEL);
	if (!ptz)
		return -ENOMEM;

	ptz->dev = &pdev->dev;
	mutex_init(&ptz->lock);
	afterveda_ptz_init_position(ptz);
	afterveda_ptz_init_motion(ptz);

	ptz->pan_pwm = devm_pwm_get(&pdev->dev, "pan");
	if (IS_ERR(ptz->pan_pwm))
		return dev_err_probe(&pdev->dev, PTR_ERR(ptz->pan_pwm),
				     "failed to get pan PWM\n");

	ptz->tilt_pwm = devm_pwm_get(&pdev->dev, "tilt");
	if (IS_ERR(ptz->tilt_pwm))
		return dev_err_probe(&pdev->dev, PTR_ERR(ptz->tilt_pwm),
				     "failed to get tilt PWM\n");

	ret = afterveda_ptz_apply_position_locked(ptz);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "failed to initialize PWM outputs\n");

	ret = afterveda_ptz_create_char_device(ptz);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "failed to create /dev/%s\n",
				     AFTERVEDA_PTZ_DEVICE_NAME);

	platform_set_drvdata(pdev, ptz);
	g_ptz = ptz;

	dev_info(&pdev->dev, "created /dev/%s pan=%d tilt=%d\n",
		 AFTERVEDA_PTZ_DEVICE_NAME, afterveda_ptz_pan_degrees(ptz),
		 afterveda_ptz_tilt_degrees(ptz));

	return 0;
}

static void afterveda_ptz_remove(struct platform_device *pdev)
{
	struct afterveda_ptz *ptz = platform_get_drvdata(pdev);

	g_ptz = NULL;
	cancel_delayed_work_sync(&ptz->motion_work);
	afterveda_ptz_destroy_char_device(ptz);
	pwm_disable(ptz->pan_pwm);
	pwm_disable(ptz->tilt_pwm);
}

static const struct of_device_id afterveda_ptz_of_match[] = {
	{ .compatible = AFTERVEDA_PTZ_COMPATIBLE },
	{ }
};
MODULE_DEVICE_TABLE(of, afterveda_ptz_of_match);

static struct platform_driver afterveda_ptz_driver = {
	.probe = afterveda_ptz_probe,
	.remove = afterveda_ptz_remove,
	.driver = {
		.name = AFTERVEDA_PTZ_DEVICE_NAME,
		.of_match_table = afterveda_ptz_of_match,
	},
};

module_platform_driver(afterveda_ptz_driver);

MODULE_AUTHOR("Afterveda");
MODULE_DESCRIPTION("Afterveda pan/tilt PWM character device driver");
MODULE_VERSION("1.1.0");
MODULE_LICENSE("GPL");
