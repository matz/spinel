# An Enumerator's yielder's to_proc, taken where the generator's rewrite
# does not see it (inside `(a; y.to_proc)`, or held in a variable), is a
# Proc whose call yields to the enumerator
p Enumerator.new { |y| [1, 2, 3].each(&("e".dup; y.to_proc)) }.to_a
p Enumerator.new { |y| pr = y.to_proc; pr.call(4); pr.(5) }.to_a
e = Enumerator.new { |y| pr = (nil; y.to_proc); %w[a b].each { |s| pr.call(s) } }
p e.next, e.next
p Enumerator.new { |y| [1, 2, 3].each(&y.to_proc) }.to_a
