# All source expressions run before a frozen receiver raises.
h = {1 => 2}
left = {2 => 3}
right = {3 => 4}
h.freeze
begin
  p h.merge!((puts "one"; left))
rescue FrozenError
  puts "frozen"
end
begin
  p h.update((puts "left"; left), (puts "right"; right))
rescue FrozenError
  puts "frozen"
end

# A later source observes the receiver before the first merge.
s = {"x" => 1}
first = {"x" => 2}
last = {"y" => 3}
p s.update(first, (p s; last))

# An explicitly passed block is evaluated even without conflicts.
def resolver
  puts "block"
  proc { |_, old, value| old + value }
end
mixed = {1 => 3, :k => "s"}
p mixed.update({}, &resolver)
p mixed.update(&resolver)

# Hash#to_proc takes one argument. A conflict passes three.
begin
  mixed.update({1 => 2}, &Hash.new(:fallback))
rescue ArgumentError
  puts "arity"
end
p mixed
