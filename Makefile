CC = gcc
CFLAGS = -Wall -Wextra -g -DGL_SILENCE_DEPRECATION
LDFLAGS = -framework OpenGL -framework Cocoa -framework IOKit \
          -L/opt/homebrew/lib -lglfw -lfftw3 -lm
INCLUDES = -I/opt/homebrew/include

TARGET = audioshader
SRCS = main.c audio.c
OBJS = $(SRCS:.c=.o)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(INCLUDES) -o $(TARGET) $(OBJS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)