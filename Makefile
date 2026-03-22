obj-m += base_convert_driver.o

KDIR := /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

all: driver app

driver:
	make -C $(KDIR) M=$(PWD) modules

app:
	gcc -Wall -o user_app user_app.c

clean:
	make -C $(KDIR) M=$(PWD) clean
	rm -f user_app