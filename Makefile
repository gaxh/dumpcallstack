
HEADERS := $(wildcard *.h)

all : example.exe

%.o : %.cpp ${HEADERS}
	${CXX} -o $@ -c $< -g -O2 -Wall

%.o : %.c ${HEADERS}
	${CC} -o $@ -c $< -g -O2 -Wall

example.exe : example.o dumpcallstack.o snprintfs.o
	${CXX} -o $@ $^

all : example2.exe

example2.exe : example2.o dumpcallstack.o snprintfs.o
	${CXX} -o $@ $^ -lpthread

clean:
	rm -f *.o
	rm -f *.exe
