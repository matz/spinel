# spinel: gc-stress
# Boxing even a local Range, Rational or Complex can collect the format
# argument list. Keep multiple results live together under GC stress.
r = 1..2
q = 1r
z = 2i
p "%s" % r, "%s" % q, "%s" % z
p "%s" % ("a".."c"), "%p" % (1.1...2.2)
