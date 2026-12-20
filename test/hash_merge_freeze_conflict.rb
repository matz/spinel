# A receiver can become frozen inside a conflict. The pending write
# must respect the new state for both a literal block and a held Proc.
h = {1 => 1}
begin
  h.update({1 => 2}) { h.freeze; 3 }
rescue FrozenError => e
  p e.class
end
p h

other = {a: 1, 2 => 2}
resolver = proc { |_, old, value| other.freeze; old + value }
begin
  other.merge!(*[{a: 3}], &resolver)
rescue FrozenError => e
  p e.class
end
p other
