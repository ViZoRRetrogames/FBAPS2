all:
	$(MAKE) -C core all
	$(MAKE) -C app all

clean:
	$(MAKE) -C core clean
	$(MAKE) -C app clean
