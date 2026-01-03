## SI7021  I2C driver

Written as LKM that creates special chardev file and reads some data from there. Can be upgraded to use driver in device tree. Written on RPI.

### Build and run

Build and load module
```
make
sudo insmod hellocdev.ko
```

Check working
You can check working just simply read data from /dev/hello0. For this purpose you can compile and run test.c
```
gcc test.c
sudo ./a.out
```

Unload module 
```
sudo rmmod hellocdev
```
