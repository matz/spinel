# insert, unshift and prepend of another kind onto a typed Array a call just built keep the value, as push does.
p (1..2).to_a.insert(1, 0.5)
p (1..3).to_a.insert(-1, 0.5, "a")
p (1..3).to_a.insert(-2, :a, 2.5)
p (1..2).to_a.insert(4, 0.5)
p (1..2).map { _1 }.insert(1, "a")
p "a b".split.insert(1, 7)
p (1..2).to_a.unshift(0.5)
p (1..2).to_a.prepend("a", 1.5)

r = (1..2).to_a.insert(0, 1.5)
p r, r.size, r.first

(1..2).to_a.insert(1, 0.5)
(1..2).to_a.unshift(0.5)

begin
  (1..2).to_a.insert(-5, 0.5)
rescue IndexError => e
  puts e.message
end
begin
  (1..2).to_a.freeze.insert(1, 0.5)
rescue FrozenError => e
  puts e.class
end
begin
  (1..2).to_a.freeze.unshift(0.5)
rescue FrozenError => e
  puts e.class
end
