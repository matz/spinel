# Random#state, private: two generators that draw the same have the same state
a = Random.new(42)
b = Random.new(42)
p a.send(:state) == b.send(:state)
p a == b
c = Random.new
d = Random.new
p c.send(:state) == d.send(:state)
p c == d
a.rand
p a.send(:state) == b.send(:state), a == b
p a.send(:state).is_a?(Integer)
begin
  Random.new(1).state
rescue NoMethodError => e
  p e.message
end
