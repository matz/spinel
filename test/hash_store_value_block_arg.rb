# Hash#store with a `&` argument the run time gives, its value read:
# it stores and answers the value; the argument runs after the key and
# the value, and one that is no Proc raises TypeError before the store.
fs = [proc { }, :to_s]
h = {}
x = h.store(1, 2, &fs[1])
p h, x

y = h.store(3, 4, &fs[0])
p h, y

s = { "a" => 1 }
z = s.store("b", 2, &fs[1])
p s, z

p({}.store(5, 6, &fs[1]))

w = h.store((puts "key"; 7), (puts "value"; 8), &(puts "blk"; fs[1]))
p h, w

bad = [proc { }, 3]
begin
  h.store(9, 10, &bad[1])
rescue TypeError => e
  p e.message
end
p h.key?(9)

begin
  {}.freeze.store(1, 2, &fs[1])
rescue => e
  p e.class
end
