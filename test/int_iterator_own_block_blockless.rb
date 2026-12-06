def t(n, &b) = n.times(&b)
e = t(3)
p e.class
p e.to_a
p t(2) { |i| i }

def u(n, &b) = n.upto(5, &b)
e = u(3)
p e.class
p e.to_a
p u(4) { |i| i }

def d(n, &b) = n.downto(1, &b)
e = d(3)
p e.class
p e.to_a
p d(2) { |i| i }

acc = []
t(3) { |i| acc << i * 2 }
u(4) { |i| acc << i }
d(2) { |i| acc << -i }
p acc
