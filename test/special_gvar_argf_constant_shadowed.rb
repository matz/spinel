# $< is ARGF's object even where the program gives the ARGF constant
# another value.
ARGF = 42
p $<.class, ARGF
