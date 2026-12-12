# B/b given fewer bits than the count pad (count - bits + 1) / 2 NUL bytes past
# the packed bits, as CRuby's pack.c does; later fields move with it.
p [""].pack("B8").bytes
p ["", 1].pack("B3C").bytes
p ["1"].pack("B9").bytes
p ["101"].pack("b20").bytes
p ["11111111"].pack("B8").bytes
p ["111111111"].pack("B4").bytes
p ["1", 7].pack("b2C").bytes
p ["10110", 7].pack("B*C").bytes
p ["a", 7].pack("H6C").bytes
p ["abc", 7].pack("h9C").bytes
