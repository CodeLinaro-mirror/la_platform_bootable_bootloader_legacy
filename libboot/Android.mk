LOCAL_PATH:= $(call my-dir)

include $(CLEAR_VARS)

LOCAL_ARM_MODE := arm

LOCAL_SRC_FILES := \
	flash.c \
	poll.c \
	tags_partition.c \
	tags_revision.c \
	tags_serialno.c \
	tags_cmdline.c \
	gpio_keypad.c \
	init.c \
	tags.c

LOCAL_C_INCLUDES := $(call include-path-for, bootloader)

LOCAL_CFLAGS := -O2 -g -W -Wall
LOCAL_CFLAGS += -march=armv6

ifneq (, $(filter msm7630_surf msm7630_ffa qsd8250_surf qsd8250_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DQCOM_SCORPION
endif
ifneq (, $(filter msm7627_surf msm7627_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X2X
endif
ifneq (, $(filter msm7625_surf msm7625_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X2X -DSURF7X25
endif

LOCAL_MODULE := libboot

include $(BUILD_RAW_STATIC_LIBRARY)
