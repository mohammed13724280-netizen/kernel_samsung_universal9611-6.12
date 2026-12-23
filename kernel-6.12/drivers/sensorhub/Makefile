#
# Makefile for the sensor hub drivers.
#

# Each configuration option enables a list of files.
ccflags-y += -I$(src)

sensors_ssp-y := ssp_platform.o ssp_data.o ssp_comm.o ssp_debug.o ssp_dev.o ssp_sysfs.o sensors_core.o \
		 ssp_iio.o ssp_scontext.o ssp_sensor_dump.o ssp_dump.o ssp_injection.o ssp_firmware.o \
		 factory/ssp_sensor.o
sensors_ssp-$(CONFIG_SENSORS_SSP_ACCELOMETER) += factory/accelometer_sensor.o
sensors_ssp-$(CONFIG_SENSORS_SSP_ACCELOMETER_LSM6DSL) += factory/Accelometer/accel_lsm6dsl.o
sensors_ssp-$(CONFIG_SENSORS_SSP_GYROSCOPE) += factory/gyroscope_sensor.o
sensors_ssp-$(CONFIG_SENSORS_SSP_GYROSCOPE_LSM6DSL) += factory/Gyroscope/gyro_lsm6dsl.o
sensors_ssp-$(CONFIG_SENSORS_SSP_MAGNETIC) += factory/magnetic_sensor.o
sensors_ssp-$(CONFIG_SENSORS_SSP_MAGNETIC_AK09918C) += factory/Magnetic/magnetic_ak09918c.o
sensors_ssp-$(CONFIG_SENSORS_SSP_LIGHT) += factory/light_sensor.o
sensors_ssp-$(CONFIG_SENSORS_SSP_LIGHT_TCS3701) += factory/Light/light_tcs3701.o

ifeq ($(CONFIG_SENSORS_SSP),m)
obj-$(CONFIG_SENSORS_SSP)		+= sensors_ssp.o
else
obj-$(CONFIG_SENSORS_SSP)		+= ssp_platform.o ssp_data.o ssp_comm.o ssp_debug.o ssp_dev.o ssp_sysfs.o sensors_core.o \
					   ssp_iio.o ssp_scontext.o ssp_sensor_dump.o ssp_dump.o ssp_injection.o ssp_firmware.o\
                                           factory/
endif
#grip_sensor
obj-$(CONFIG_SENSORS_A96T3X6)		+= a96t3x6.o
obj-$(CONFIG_SENSORS_A96T3X6_WIFI)		+= a96t3x6_wifi.o
obj-$(CONFIG_SENSORS_A96T3X6_SUB)	+= a96t3x6_sub.o
obj-$(CONFIG_SENSORS_TC3XXK)  		+= tc3xxk.o
obj-$(CONFIG_SENSORS_SX9360)  		+= sx9360.o
obj-$(CONFIG_SENSORS_SX9360_SUB)	+= sx9360_sub.o
obj-$(CONFIG_SENSORS_ISG5320A)		+= isg5320a.o
obj-$(CONFIG_SENSORS_ISG5320A_SUB)	+= isg5320a_sub.o
