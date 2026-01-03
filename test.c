#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

int main() {
	int fd;
	char value[30];
	fd = open("/dev/hello0", O_RDWR);

	if (fd < 0) {
		perror("open error");
		return fd;
	}
	
	if (read(fd, value, 30) != -1) {
		puts(value);
	}

	close(fd);
	return 0;
	
}
