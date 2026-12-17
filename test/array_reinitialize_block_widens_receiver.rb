# initialize run again on an Array through send, with a block whose values
# (its last expression and a `next`) are of another kind than the
# Array's elements, whether or not the call's value is used; and
# Array.new with such a block.
a = [1, 2]
a.send(:initialize, 3) { |i| i.to_s }
p a
b = [1, 2]
b.send(:initialize, 3) { |i| next(1.5) if ARGV.size > 99; i.to_s }
p b
c = [1, 2]
r = c.send(:initialize, 2) { |i| next(1.5) if i == 1; i.to_s }
p r, r.equal?(c)
r1 = Array.new(3) { |i| next "x" if i > 5; i * 2 }
p r1
r2 = Array.new(3) { |i| next({ "k" => 1 }) if i == 1; i.to_s }
p r2
r3 = Array.new(3) { |i| next 1.5 if i > 5; i.to_s }
p r3
