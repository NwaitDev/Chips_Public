.PHONY: all clean transform compile prune

BIP_METAMODEL := ../metamodels/BIP.ecore
PRUNE_FLAGS ?=
OUT ?= $(patsubst %.bip.xmi,%.pruned.bip.xmi,$(IN))

all:transformations/chips2bip.emftvm BipPrune.class

emftvm.class: emftvm.java
	javac -cp "lib/*" emftvm.java

BipPrune.class: BipPrune.java
	javac -cp "lib/*" BipPrune.java

transformations/chips2bip.emftvm: emftvm.class
	./emftvm.sh -c transformations/chips2bip.atl

prune: BipPrune.class
	$(if $(IN),,$(error usage: make prune IN=<model>.bip.xmi [OUT=<model>.xmi] [PRUNE_FLAGS="-p -v -r <root>"]))
	./bipprune.sh $(PRUNE_FLAGS) $(BIP_METAMODEL) $(IN) $(OUT)

clean:
	rm *.class transformations/*.emftvm