# Array#values_at with a Float Range, on an Array held in a local that may be
# nil: the run its ends cover, as to_int reads them, as on a typed Array.
b = [10, 20, 30]
b = nil if ARGV.size > 99
p b.values_at(0.5..1.5)
p b.values_at(0.5...1.5)
p b.values_at(1.9..4.2)
p b.values_at(-2.5..-1.0)
p b.values_at(2, 0.0..0.9, 0)
c = [10, 20, 30, 40, 50]
c = nil if ARGV.size > 99
p c.values_at(4, (0.5..1.5), 3)
p c.values_at(1..2, 3.5..)
p((c.values_at(-9.0..1.0) rescue $!))
p [10, 20, 30].values_at(0.5..1.5)
