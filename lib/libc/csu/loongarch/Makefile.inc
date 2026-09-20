CFLAGS+=	-DCRT_IRELOC_RELA
# No crti.o/crtn.o: the obsolete _init/_fini functions do not exist.
CFLAGS+=	-DCRT_NO_INIT
