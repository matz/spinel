# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# Enumerable#take and #first make their Array of the count before they
# walk: a count past the largest Array is ArgumentError, where Array#take
# and Array#first answer what there is.
n = 2**63 - 1
m = [2**62, "x"][0]
p(((1..3).take(n) rescue $!))
p(((1...4).take(m) rescue $!))
p(((1..3).first(n) rescue $!))
p(((1..).take(n) rescue $!))
p(((1..3).take(5)))
p(({a: 1}.take(n) rescue $!))
p(({a: 1}.first(m) rescue $!))
p(([1].cycle.take(n) rescue $!))
p(([1].cycle.first(n) rescue $!))
p(([1, 2].each.take(n) rescue $!))
p(([1, 2].each_slice(1).first(n) rescue $!))
p(([1, 2].each_slice(1).take(m) rescue $!))
p [1, 2].take(n), [1, 2].first(m)
p (1..).lazy.take(n).first(2)
