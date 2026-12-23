inf = Float::INFINITY
p((1..inf).step(-2) { |v| break v })
p((2.0..inf).step(-1.5) { |v| break v })
p((1...inf).step(-2) { |v| break v })
p((1..inf).step(2).first(3))
p((1..inf).step.first(3))
p(((1..inf) % 2).first(3))
p((1.5..inf).step(2.5).first(3))
p((1..-inf).step(-2).first(3))
a = []; (1..inf).step(2) { |v| a << v; break if a.size >= 3 }; p a
a = []; (1.5..inf).step(2) { |v| a << v; break if a.size >= 3 }; p a
a = []; (1..).step(-2) { |v| a << v; break if a.size >= 3 }; p a
a = []; (1.0..).step(-1.5) { |v| a << v; break if a.size >= 3 }; p a
a = []; (1..).step(2) { |v| a << v; break if a.size >= 3 }; p a
p((1..-inf).step(-inf).first(3))
p((1..-inf).step(-inf).to_a)
p((1.5..inf).step(inf).first(3))
p(((1.5..inf) % inf).to_a)
p((1.5..-inf).step(-inf).size)
p((1.5..inf).step(inf).size)
p((inf..inf).step(1).to_a)
p((-inf..-inf).step(-1).to_a)
p((inf..inf).step(1).take(2))
a = []; (inf..inf).step(1) { |v| a << v }; p a
a = []; (-inf..-inf).step(-1) { |v| a << v }; p a
a = []; (1..-inf).step(-inf) { |v| a << v }; p a
a = []; (1.5..inf).step(inf) { |v| a << v }; p a
