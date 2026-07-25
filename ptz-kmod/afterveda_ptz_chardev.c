#include "afterveda_ptz.h"

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/version.h>

static ssize_t afterveda_ptz_read(struct file *file, char __user *user_buf,
				  size_t count, loff_t *ppos)
{
	struct afterveda_ptz *ptz = file->private_data;
	char buf[120];
	int len;

	mutex_lock(&ptz->lock);
	len = scnprintf(buf, sizeof(buf), "pan=%d tilt=%d pan_speed=%d tilt_speed=%d\n",
			afterveda_ptz_pan_degrees(ptz),
			afterveda_ptz_tilt_degrees(ptz),
			ptz->pan_speed_mdeg_s / AFTERVEDA_PTZ_MDEG_PER_DEG,
			ptz->tilt_speed_mdeg_s / AFTERVEDA_PTZ_MDEG_PER_DEG);
	mutex_unlock(&ptz->lock);

	return simple_read_from_buffer(user_buf, count, ppos, buf, len);
}

static ssize_t afterveda_ptz_write(struct file *file, const char __user *user_buf,
				   size_t count, loff_t *ppos)
{
	struct afterveda_ptz *ptz = file->private_data;
	char command[64];
	char *trimmed;
	size_t len;
	int ret;

	if (!count)
		return 0;
	if (count >= sizeof(command))
		return -E2BIG;

	len = count;
	if (copy_from_user(command, user_buf, len))
		return -EFAULT;
	command[len] = '\0';
	if (memchr(command, '\0', len))
		return -EINVAL;
	trimmed = strim(command);
	if (!*trimmed)
		return -EINVAL;

	mutex_lock(&ptz->lock);
	ret = afterveda_ptz_run_command_locked(ptz, trimmed);
	mutex_unlock(&ptz->lock);

	return ret ? ret : count;
}

static int afterveda_ptz_open(struct inode *inode, struct file *file)
{
	struct afterveda_ptz *ptz = container_of(inode->i_cdev, struct afterveda_ptz, cdev);

	file->private_data = ptz;
	return 0;
}

static const struct file_operations afterveda_ptz_fops = {
	.owner = THIS_MODULE,
	.open = afterveda_ptz_open,
	.read = afterveda_ptz_read,
	.write = afterveda_ptz_write,
	.llseek = noop_llseek,
};

int afterveda_ptz_create_char_device(struct afterveda_ptz *ptz)
{
	int ret;

	ret = alloc_chrdev_region(&ptz->devt, 0, 1, AFTERVEDA_PTZ_DEVICE_NAME);
	if (ret)
		return ret;

	cdev_init(&ptz->cdev, &afterveda_ptz_fops);
	ptz->cdev.owner = THIS_MODULE;
	ret = cdev_add(&ptz->cdev, ptz->devt, 1);
	if (ret)
		goto unregister_region;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	ptz->class = class_create(AFTERVEDA_PTZ_DEVICE_NAME);
#else
	ptz->class = class_create(THIS_MODULE, AFTERVEDA_PTZ_DEVICE_NAME);
#endif
	if (IS_ERR(ptz->class)) {
		ret = PTR_ERR(ptz->class);
		ptz->class = NULL;
		goto delete_cdev;
	}

	ptz->cdev_device = device_create(ptz->class, ptz->dev, ptz->devt, NULL,
					 AFTERVEDA_PTZ_DEVICE_NAME);
	if (IS_ERR(ptz->cdev_device)) {
		ret = PTR_ERR(ptz->cdev_device);
		ptz->cdev_device = NULL;
		goto destroy_class;
	}

	return 0;

destroy_class:
	class_destroy(ptz->class);
delete_cdev:
	cdev_del(&ptz->cdev);
unregister_region:
	unregister_chrdev_region(ptz->devt, 1);
	return ret;
}

void afterveda_ptz_destroy_char_device(struct afterveda_ptz *ptz)
{
	if (ptz->cdev_device)
		device_destroy(ptz->class, ptz->devt);
	if (ptz->class)
		class_destroy(ptz->class);
	cdev_del(&ptz->cdev);
	unregister_chrdev_region(ptz->devt, 1);
}
