# step with no argument on a Range held boxed (beside nil) steps by 1, as
# on a typed Range, an endless one as an Enumerator.
r = (1..4)
r = nil if ARGV.size > 99
p r.step(2).to_a
p r.step.to_a
e = (1..)
e = nil if ARGV.size > 99
p e.step.first(2)
p e.step.size
f = (1.0..2.0)
f = nil if ARGV.size > 99
p f.step.to_a
def g(r) = r.step.to_a
p g(1..3)
begin
  g(nil)
rescue NoMethodError => x
  p x.message
end
x = (1..4)
x = nil if ARGV.size > 99
p x.step.map { |i| i * 2 }
