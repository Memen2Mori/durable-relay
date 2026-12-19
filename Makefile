# ============================================================
# durable-relay
#   make                              编译（宿主机）
#   make CC=aarch64-linux-gnu-gcc     交叉编译
#   make clean                        清理
# ============================================================

CC       ?= gcc
CFLAGS   ?= -O2 -std=gnu11
CFLAGS   += -Wall -Wextra -MMD -MP
LDFLAGS  ?=

OBJ_DIR  := build

APP_TARGET  := collector
RECV_TARGET := receiver
DEV_TARGET  := fake_device
TARGETS     := $(APP_TARGET) $(RECV_TARGET) $(DEV_TARGET)

APP_SRCS  := src/main.c src/config.c src/logger.c src/net.c src/pending.c src/io.c
RECV_SRC  := tools/receiver.c
DEV_SRC   := tools/fake_device.c

APP_OBJS  := $(APP_SRCS:src/%.c=$(OBJ_DIR)/%.o)
RECV_OBJ  := $(RECV_SRC:tools/%.c=$(OBJ_DIR)/%.o)
DEV_OBJ   := $(DEV_SRC:tools/%.c=$(OBJ_DIR)/%.o)

DEPS := $(APP_OBJS:.o=.d) $(RECV_OBJ:.o=.d) $(DEV_OBJ:.o=.d)

.PHONY: all clean

all: $(TARGETS)

$(APP_TARGET): $(APP_OBJS)
	$(CC) $^ -o $@ $(LDFLAGS)

$(RECV_TARGET): $(RECV_OBJ)
	$(CC) $^ -o $@ $(LDFLAGS)

$(DEV_TARGET): $(DEV_OBJ)
	$(CC) $^ -o $@ $(LDFLAGS)

$(OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: tools/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ_DIR) $(TARGETS)

-include $(DEPS)
