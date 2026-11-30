# A boxed Proc called with an empty [] literal: the C builds, and the
# Array spreads over the parameters.
pr = proc { |a, *d| [a, d] }
pr = nil if ARGV.size > 99
p pr.call([])
p pr.call([5])
p pr.call([5, 6, 7])
q = proc { |x| x }
q = 1 if ARGV.size > 99
p q.call([])
