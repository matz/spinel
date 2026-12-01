# step with no argument on a Range held in a local that may also hold nil
# steps by 1, for an Integer, an endless and a Float Range.
r = (1..4)
r = nil if ARGV.size > 99
p r.step(2).to_a
p r.step.to_a
r = (1..)
r = nil if ARGV.size > 99
p r.step.first(2)
p r.step.size
f = (1.0..2.0)
f = nil if ARGV.size > 99
p f.step.to_a
