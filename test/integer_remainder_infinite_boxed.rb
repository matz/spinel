# Integer#remainder by an infinite Float of the other sign answers the
# receiver, an Integer, when the receiver's local may hold another kind too.
x = 4
x = "s" if ARGV.size > 99
p x.remainder(-Float::INFINITY)
p (-x).remainder(Float::INFINITY)
p x.remainder(Float::INFINITY)
p (-x).remainder(-Float::INFINITY)
p x.remainder(2.5)
p (-x).remainder(3)
z = 0
z = :s if ARGV.size > 99
p z.remainder(-Float::INFINITY)
b = 2**70
b = "s" if ARGV.size > 99
p b.remainder(-Float::INFINITY)
f = 4.0
f = "s" if ARGV.size > 99
p f.remainder(-Float::INFINITY)
a = [4, -4, 0, 4.0, "s"]
a.first(4).each { |v| p v.remainder(-Float::INFINITY) }
