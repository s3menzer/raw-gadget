# SPDX-License-Identifier: Apache-2.0

CC=gcc
CFLAGS=-O2 -Wall -g

.PHONY: all

all: printer


printer: printer.c
	$(CC) -o $@ $< $(CFLAGS) -lpthread
