# spinel: int64
# Time.at with an Integer or a Rational held in a value of more than one
# type reads the seconds exactly, not through a Float.
p Time.at([2**53 + 1, nil][0]).to_i
p Time.at([1167609600 + Rational(1, 1000000000), nil][0]).nsec
p Time.at([2**60 + 1, nil][0]) - Time.at(2**60)

def id(v) = v
id("x") if ARGV.size > 99
p Time.at(id(2**53 + 1)).to_i
p Time.at(id(Rational(3, 2))).nsec

# a Float and a Time in such a value are read as before
p Time.at([1.5, nil][0]).usec
t = Time.at(100)
p Time.at([t, 1][0]).to_i

# the forms with a sub-second count and with in:
p Time.at([2**53 + 1, nil][0], 5).usec
p Time.at([2**53 + 1, nil][0], 5).to_i
p Time.at([2**53 + 1, nil][0], in: "+09:00").to_i
p Time.at([Rational(7, 4), nil][0], in: "UTC").nsec

# anything else is CRuby's TypeError
p((Time.at(["x", 1][0]) rescue $!.message))
p((Time.at([nil, 1][0]) rescue $!.message))
