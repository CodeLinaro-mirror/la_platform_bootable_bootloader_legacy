LOCAL_PATH:= $(call my-dir)

include $(CLEAR_VARS)

LOCAL_ARM_MODE := arm

LOCAL_SRC_FILES := irq.S dcc.S jtag.S misc.S

LOCAL_C_INCLUDES := $(call include-path-for, bootloader)

LOCAL_CFLAGS := -O2 -g -W -Wall
LOCAL_CFLAGS += -march=armv6

ifeq ($(BOARD_USES_QCOM_HARDWARE),true)
ifneq (, $(filter msm7630_surf msm7630_ffa qsd8250_surf qsd8250_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DQCOM_SCORPION
  LOCAL_C_INCLUDES += vendor/qcom-proprietary/hardware
  LOCAL_SRC_FILES += ../../../../vendor/qcom-proprietary/hardware/scorpion/sc_sa_fuse_ro.S
endif
ifneq (, $(filter qsd8250_surf qsd8250_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF8K
endif
ifneq (, $(filter msm7630_surf msm7630_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X30
endif
ifneq (, $(filter msm7627_surf msm7627_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X2X
endif
endif

LOCAL_MODULE := libboot_arch_armv6

include $(BUILD_RAW_STATIC_LIBRARY)
