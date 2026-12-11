# spinel: int64
# A precision is not part of the width: %c ignores it and a Bignum's %d
# reads it as the minimum digit count, with the 0, + and space flags.
b = 2**70
p format("[%5.3c]", 65)
p format("[%-5.3c]", "xy")
p format("[%.3c]", 65)
p format("%300c", 65).size
p format("[%025d]", b)
p format("[%025d]", -b)
p format("[%-25d]", b)
p format("[%+d]", b)
p format("[% d]", b)
p format("[%+d]", -b)
p format("[%+030d]", b)
p format("[% 030d]", -b)
p format("[%30.25d]", b)
p format("[%-30.25d]", -b)
p format("[%030.25d]", b)
p format("[%+.25d]", b)
p format("[%#d]", b)
p format("[%#x]", b)
p format("[%025i]", b)
p format("[%025u]", -b)
p "[%025d]" % b
p "[%-+10.5d]" % [b]
p format("[%*d]", 30, b)
p format("[%-*.*d]", 30, 24, -b)
p format("[%025x]", -b)
p format("[%.25o]", b)
