LOCAL_PATH:= $(call my-dir)
include $(CLEAR_VARS)

LOCAL_ARM_MODE := arm

LOCAL_C_INCLUDES := $(call include-path-for, bootloader mkbootimg)

LOCAL_SRC_FILES := init.S main.c usbloader.c

LOCAL_CFLAGS := -O2 -g -W -Wall
LOCAL_CFLAGS += -march=armv6
LOCAL_CFLAGS += -DPRODUCTNAME='"$(strip $(TARGET_BOOTLOADER_BOARD_NAME))"'
LOCAL_C_INCLUDES += vendor/qcom/$(TARGET_PRODUCT)

ifeq ($(BOARD_USES_QCOM_HARDWARE),true)
  LOCAL_CFLAGS += -DUSE_SMEM

ifneq (, $(filter qsd8250_surf qsd8250_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DQCOM_SCORPION -DSURF8K
endif

ifneq (, $(filter msm7630_surf msm7630_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DQCOM_SCORPION -DSURF7X30 -DSURF7X30_BYPASS_CONSOLE_INIT
endif

ifneq (, $(filter msm7625_surf msm7625_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X2X -DSURF7X25
 
 ifeq (msm7625_ffa, $(TARGET_PRODUCT))
    LOCAL_CFLAGS += -DFFA7627_BYPASS_CONSOLE_INIT
 endif

 endif

ifneq (, $(filter msm7627_surf msm7627_ffa, $(TARGET_PRODUCT)))
  LOCAL_CFLAGS += -DSURF7X2X

  ifeq (msm7627_ffa, $(TARGET_PRODUCT))
    LOCAL_CFLAGS += -DFFA7627_BYPASS_CONSOLE_INIT
  endif
endif
endif

LOCAL_MODULE := usbloader

LOCAL_MODULE_PATH := $(PRODUCT_OUT)
LOCAL_STATIC_LIBRARIES := $(TARGET_BOOTLOADER_LIBS) libboot libboot_c 

include $(BUILD_RAW_EXECUTABLE)

$(LOCAL_BUILT_MODULE) : PRIVATE_LINK_SCRIPT := $(TARGET_BOOTLOADER_LINK_SCRIPT)
