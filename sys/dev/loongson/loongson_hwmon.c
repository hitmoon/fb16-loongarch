/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 *
 * Loongson-3 hardware monitoring driver (on-die IOCSR CPUTEMP and
 * System Management Controller mailbox sensors / fans).
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/loongarchreg.h>

#define	TZ_ZEROC			2731

/* SMC mailbox message bit layout (LOONGARCH_IOCSR_SMCMBX). */
#define	SMC_MSG_ID_SHIFT		0
#define	SMC_MSG_ID_MASK			0xffU
#define	SMC_MSG_INFO_SHIFT		8
#define	SMC_MSG_INFO_MASK		0xfU
#define	SMC_MSG_VAL_SHIFT		12
#define	SMC_MSG_VAL_MASK		0xfffU
#define	SMC_MSG_CMD_SHIFT		24
#define	SMC_MSG_CMD_MASK		0x3fU
#define	SMC_MSG_EXTRA_SHIFT		30
#define	SMC_MSG_EXTRA_MASK		0x1U
#define	SMC_MSG_COMPLETE		(1U << 31)

/* SMC return status codes (returned in the cmd field). */
#define	SMC_RET_OK			0
#define	SMC_RET_ERROR			1
#define	SMC_RET_NOCMD			2
#define	SMC_RET_INVAL			3

/* SMC commands. */
#define	SMC_CMD_GET_VERSION		0x1
#define	SMC_CMD_GET_FEATURE		0x2
#define	SMC_CMD_GET_SENSOR_NUM		0x4
#define	SMC_CMD_GET_SENSOR_STATUS	0x5
#define	SMC_CMD_GET_FAN_NUM		0x6
#define	SMC_CMD_GET_FAN_INFO		0x7
#define	SMC_CMD_SET_FAN_INFO		0x8

/* SMC features. */
#define	SMC_FEATURE_SENSOR		0
#define	SMC_FEATURE_SENSOR_ENABLE	(1U << 0)
#define	SMC_FEATURE_FAN			1
#define	SMC_FEATURE_FAN_ENABLE		(1U << 0)

/* Sensor / fan info sub-selectors. */
#define	SMC_SENSOR_INFO_TYPE		0
#define	SMC_SENSOR_INFO_TEMP		1
#define	SMC_FAN_INFO_LEVEL		0

#define	SMC_MAX_SENSORS			16
#define	SMC_MAX_FANS			8

struct loongson_hwmon_softc {
	device_t	sc_dev;
	struct sx	sc_smc_lock;
	bool		sc_has_cputemp;
	bool		sc_has_smc;
	uint32_t	sc_smc_version;
	uint32_t	sc_sensor_features;
	uint32_t	sc_fan_features;
};

static int
loongson_hwmon_smc_xfer(struct loongson_hwmon_softc *sc, uint32_t id,
    uint32_t info, uint32_t cmd, uint32_t val, uint32_t extra, uint32_t *out)
{
	uint64_t misc;
	uint32_t msg, req, ret_cmd;
	int error, retries;

	sx_xlock(&sc->sc_smc_lock);

	msg = iocsr_read32(LOONGARCH_IOCSR_SMCMBX);
	if ((msg & SMC_MSG_COMPLETE) == 0) {
		sx_xunlock(&sc->sc_smc_lock);
		return (EBUSY);
	}

	req = ((id & SMC_MSG_ID_MASK) << SMC_MSG_ID_SHIFT) |
	    ((info & SMC_MSG_INFO_MASK) << SMC_MSG_INFO_SHIFT) |
	    ((val & SMC_MSG_VAL_MASK) << SMC_MSG_VAL_SHIFT) |
	    ((cmd & SMC_MSG_CMD_MASK) << SMC_MSG_CMD_SHIFT) |
	    ((extra & SMC_MSG_EXTRA_MASK) << SMC_MSG_EXTRA_SHIFT);

	iocsr_write32(req, LOONGARCH_IOCSR_SMCMBX);
	misc = iocsr_read64(LOONGARCH_IOCSR_MISC_FUNC);
	iocsr_write64(misc | IOCSR_MISC_FUNC_SOFT_INT,
	    LOONGARCH_IOCSR_MISC_FUNC);

	for (retries = 0; retries < 200; retries++) {
		msg = iocsr_read32(LOONGARCH_IOCSR_SMCMBX);
		if ((msg & SMC_MSG_COMPLETE) != 0)
			break;
		if (retries < 100 || cold)
			DELAY(10);
		else
			pause_sbt("lshwmon", mstosbt(1), 0, 0);
	}

	if ((msg & SMC_MSG_COMPLETE) == 0) {
		sx_xunlock(&sc->sc_smc_lock);
		return (ETIMEDOUT);
	}

	ret_cmd = (msg >> SMC_MSG_CMD_SHIFT) & SMC_MSG_CMD_MASK;
	switch (ret_cmd) {
	case SMC_RET_OK:
		if (out != NULL)
			*out = (msg >> SMC_MSG_VAL_SHIFT) & SMC_MSG_VAL_MASK;
		error = 0;
		break;
	case SMC_RET_INVAL:
		error = EINVAL;
		break;
	case SMC_RET_NOCMD:
		error = EOPNOTSUPP;
		break;
	default:
		error = EIO;
		break;
	}

	sx_xunlock(&sc->sc_smc_lock);
	return (error);
}

static int
loongson_hwmon_cputemp_sysctl(SYSCTL_HANDLER_ARGS)
{
	uint32_t raw;
	int deg_c, dkelvin;

	raw = iocsr_read32(LOONGARCH_IOCSR_CPUTEMP);
	deg_c = (int)(int8_t)(raw & 0xffU);
	dkelvin = deg_c * 10 + TZ_ZEROC;

	return (sysctl_handle_int(oidp, &dkelvin, 0, req));
}

static int
loongson_hwmon_cputemp_raw_sysctl(SYSCTL_HANDLER_ARGS)
{
	uint32_t raw;

	raw = iocsr_read32(LOONGARCH_IOCSR_CPUTEMP);
	return (sysctl_handle_32(oidp, &raw, 0, req));
}

static int
loongson_hwmon_smc_sensor_temp_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct loongson_hwmon_softc *sc = arg1;
	int sensor = (int)arg2;
	uint32_t raw;
	int deg_c, dkelvin, error;

	error = loongson_hwmon_smc_xfer(sc, (uint32_t)sensor,
	    SMC_SENSOR_INFO_TEMP, SMC_CMD_GET_SENSOR_STATUS, 0, 0, &raw);
	if (error != 0)
		return (error);

	/* 12-bit signed Celsius reading in the SMC val field. */
	deg_c = ((int)(raw << 20)) >> 20;
	dkelvin = deg_c * 10 + TZ_ZEROC;

	return (sysctl_handle_int(oidp, &dkelvin, 0, req));
}

static int
loongson_hwmon_smc_sensor_type_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct loongson_hwmon_softc *sc = arg1;
	int sensor = (int)arg2;
	uint32_t raw;
	int error;

	error = loongson_hwmon_smc_xfer(sc, (uint32_t)sensor,
	    SMC_SENSOR_INFO_TYPE, SMC_CMD_GET_SENSOR_STATUS, 0, 0, &raw);
	if (error != 0)
		return (error);

	return (sysctl_handle_32(oidp, &raw, 0, req));
}

static int
loongson_hwmon_smc_fan_level_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct loongson_hwmon_softc *sc = arg1;
	int fan = (int)arg2;
	uint32_t raw;
	int error, level;

	error = loongson_hwmon_smc_xfer(sc, (uint32_t)fan, SMC_FAN_INFO_LEVEL,
	    SMC_CMD_GET_FAN_INFO, 0, 0, &raw);
	if (error != 0)
		return (error);

	level = (int)raw;
	error = sysctl_handle_int(oidp, &level, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (level < 0 || level > 255)
		return (EINVAL);

	return (loongson_hwmon_smc_xfer(sc, (uint32_t)fan, SMC_FAN_INFO_LEVEL,
	    SMC_CMD_SET_FAN_INFO, (uint32_t)level, 0, &raw));
}

static void
loongson_hwmon_identify(driver_t *driver, device_t parent)
{
	uint64_t features;
	uint32_t smcmbx;

	if (device_find_child(parent, "loongson_hwmon", DEVICE_UNIT_ANY) != NULL)
		return;

	features = iocsr_read64(LOONGARCH_IOCSR_FEATURES);
	smcmbx = iocsr_read32(LOONGARCH_IOCSR_SMCMBX);
	if ((features & IOCSRF_TEMP) == 0 && (smcmbx & SMC_MSG_COMPLETE) == 0)
		return;

	if (BUS_ADD_CHILD(parent, 0, "loongson_hwmon", 0) == NULL)
		device_printf(parent, "failed to add loongson_hwmon\n");
}

static int
loongson_hwmon_probe(device_t dev)
{

	device_set_desc(dev, "Loongson CPU/SMC Hardware Monitor");
	return (BUS_PROBE_DEFAULT);
}

static int
loongson_hwmon_attach(device_t dev)
{
	struct loongson_hwmon_softc *sc;
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid *tree, *smc_node, *sensors_node, *fans_node, *child;
	uint64_t features;
	uint32_t num, val;
	char name[16];
	u_int i;
	int error;

	sc = device_get_softc(dev);
	sc->sc_dev = dev;
	sx_init(&sc->sc_smc_lock, "loongson_smc");

	ctx = device_get_sysctl_ctx(dev);
	tree = device_get_sysctl_tree(dev);

	features = iocsr_read64(LOONGARCH_IOCSR_FEATURES);
	if ((features & IOCSRF_TEMP) != 0) {
		sc->sc_has_cputemp = true;
		SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO,
		    "cpu_temperature",
		    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE,
		    sc, 0, loongson_hwmon_cputemp_sysctl, "IK",
		    "On-die CPU temperature");
		SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO,
		    "cpu_temp_raw",
		    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE,
		    sc, 0, loongson_hwmon_cputemp_raw_sysctl, "IX",
		    "Raw IOCSR CPUTEMP (0x428) register value");
	}

	error = loongson_hwmon_smc_xfer(sc, 0, 0, SMC_CMD_GET_VERSION, 0, 0,
	    &sc->sc_smc_version);
	if (error == 0) {
		sc->sc_has_smc = true;
		smc_node = SYSCTL_ADD_NODE(ctx, SYSCTL_CHILDREN(tree), OID_AUTO,
		    "smc", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
		    "Loongson SMC mailbox telemetry");
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(smc_node), OID_AUTO,
		    "version", CTLFLAG_RD, &sc->sc_smc_version, 0,
		    "SMC firmware interface version");

		if (loongson_hwmon_smc_xfer(sc, SMC_FEATURE_SENSOR, 0,
		    SMC_CMD_GET_FEATURE, 0, 0, &val) == 0)
			sc->sc_sensor_features = val;
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(smc_node), OID_AUTO,
		    "sensor_features", CTLFLAG_RD, &sc->sc_sensor_features, 0,
		    "SMC sensor feature mask");

		if (loongson_hwmon_smc_xfer(sc, SMC_FEATURE_FAN, 0,
		    SMC_CMD_GET_FEATURE, 0, 0, &val) == 0)
			sc->sc_fan_features = val;
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(smc_node), OID_AUTO,
		    "fan_features", CTLFLAG_RD, &sc->sc_fan_features, 0,
		    "SMC fan feature mask");

		if ((sc->sc_sensor_features & SMC_FEATURE_SENSOR_ENABLE) != 0 &&
		    loongson_hwmon_smc_xfer(sc, 0, 0, SMC_CMD_GET_SENSOR_NUM, 0,
		    0, &num) == 0 && num > 0) {
			if (num > SMC_MAX_SENSORS)
				num = SMC_MAX_SENSORS;
			sensors_node = SYSCTL_ADD_NODE(ctx,
			    SYSCTL_CHILDREN(tree), OID_AUTO, "sensor",
			    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
			    "SMC temperature sensors");
			for (i = 0; i < num; i++) {
				snprintf(name, sizeof(name), "%u", i);
				child = SYSCTL_ADD_NODE(ctx,
				    SYSCTL_CHILDREN(sensors_node), OID_AUTO,
				    name, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
				    "SMC sensor");
				SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(child),
				    OID_AUTO, "type",
				    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE,
				    sc, i,
				    loongson_hwmon_smc_sensor_type_sysctl,
				    "IU", "SMC sensor type");
				SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(child),
				    OID_AUTO, "temperature",
				    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE,
				    sc, i,
				    loongson_hwmon_smc_sensor_temp_sysctl,
				    "IK", "SMC sensor temperature");
			}
		}

		if ((sc->sc_fan_features & SMC_FEATURE_FAN_ENABLE) != 0 &&
		    loongson_hwmon_smc_xfer(sc, 0, 0, SMC_CMD_GET_FAN_NUM, 0, 0,
		    &num) == 0 && num > 0) {
			if (num > SMC_MAX_FANS)
				num = SMC_MAX_FANS;
			fans_node = SYSCTL_ADD_NODE(ctx, SYSCTL_CHILDREN(tree),
			    OID_AUTO, "fan", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
			    "SMC fan controllers");
			for (i = 0; i < num; i++) {
				snprintf(name, sizeof(name), "%u", i);
				child = SYSCTL_ADD_NODE(ctx,
				    SYSCTL_CHILDREN(fans_node), OID_AUTO,
				    name, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
				    "SMC fan");
				SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(child),
				    OID_AUTO, "level",
				    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE,
				    sc, i,
				    loongson_hwmon_smc_fan_level_sysctl, "I",
				    "SMC fan level (0-255)");
			}
		}
	}

	if (!sc->sc_has_cputemp && !sc->sc_has_smc) {
		sx_destroy(&sc->sc_smc_lock);
		return (ENXIO);
	}

	if (bootverbose)
		device_printf(dev, "cputemp=%s smc=%s (ver=%u)\n",
		    sc->sc_has_cputemp ? "yes" : "no",
		    sc->sc_has_smc ? "yes" : "no", sc->sc_smc_version);

	return (0);
}

static int
loongson_hwmon_detach(device_t dev)
{
	struct loongson_hwmon_softc *sc;

	sc = device_get_softc(dev);
	sx_destroy(&sc->sc_smc_lock);
	return (0);
}

static device_method_t loongson_hwmon_methods[] = {
	DEVMETHOD(device_identify,	loongson_hwmon_identify),
	DEVMETHOD(device_probe,		loongson_hwmon_probe),
	DEVMETHOD(device_attach,	loongson_hwmon_attach),
	DEVMETHOD(device_detach,	loongson_hwmon_detach),
	DEVMETHOD_END
};

static driver_t loongson_hwmon_driver = {
	"loongson_hwmon",
	loongson_hwmon_methods,
	sizeof(struct loongson_hwmon_softc),
};

DRIVER_MODULE(loongson_hwmon, nexus, loongson_hwmon_driver, NULL, NULL);
MODULE_VERSION(loongson_hwmon, 1);
