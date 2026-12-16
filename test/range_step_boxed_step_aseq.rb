# A blockless step whose step is held boxed (read out of an Array of mixed
# values) answers what CRuby's does: an Enumerator::ArithmeticSequence for a
# number, and for anything else a plain Enumerator whose walk raises.
vals = [2, "x", 0.5, nil, 3]
s = vals[0]
e = (1..10).step(s)
p e.class, e.to_a, e.size
p (1..10).step(s).map { |x| x * 10 }
f = (1.0..2.0).step(vals[2])
p f.class, f.to_a
p 1.step(10, vals[4]).class, 1.step(10, vals[4]).to_a
p 1.step(4, vals[3]).to_a
bad = (1..10).step(vals[1])
p bad.class
begin
  bad.to_a
rescue TypeError => ex
  puts "TypeError: #{ex.message}"
end
nilstep = (1..3).step(vals[3])
p nilstep.class
