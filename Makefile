STAGES = lexer parser semantic tacgen opt1 asmgen opt2 linker

all:
	for s in $(STAGES); do g++ -std=c++17 -o $$s src/$$s/$$s.cpp || exit 1; done
	chmod +x citu

clean:
	rm -f $(STAGES)
	rm -rf outputs

test: all
	tests/run.sh
