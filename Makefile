
HEADERS := $(wildcard *.h)

all : example.exe

%.o : %.cpp ${HEADERS}
	${CXX} -o $@ -c $< -g -O2 -Wall

example.exe : example.o dumpcallstack.o
	${CXX} -o $@ $^

clean:
	rm -f *.o
	rm -f *.exe
