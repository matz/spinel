# H and h take a nibble of any byte as CRuby does: an ASCII letter's low
# bits plus 9, another byte's low bits (so a non-ASCII byte is no error and
# no letter).
def id(x) = x
id([1]); id("s")
p id(["héllo"]).pack(id("H*"))
p id(["héllo"]).pack(id("h*"))
p ["héllo"].pack("H*")
p ["zz"].pack("H*")
p ["gG"].pack("h*")
p ["1fz"].pack("H3")
p ["1f"].pack("H6")
p ["@[`{"].pack("H*")
p ["0123456789abcdefABCDEF"].pack("H*")
