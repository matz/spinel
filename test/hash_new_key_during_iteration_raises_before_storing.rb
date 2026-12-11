# A new key stored while the Hash is being iterated raises before it goes in
h = { a: 1, b: 2 }
begin
  h.each { |k, v| h[:c] = v }
rescue => e
  p e.class
end
p h

s = { "x" => 1 }
begin
  s.each { |k, v| s["y"] = v; puts "not reached" }
rescue RuntimeError => e
  p e.message
end
p s

i = { 1 => 2 }
begin
  i.each_key { |k| i[k + 1] = 0 }
rescue RuntimeError => e
  p e.message
end
p i

# overwriting an existing key is allowed
h.each { |k, v| h[k] = v * 10 }
p h

# a select! that adds a key
m = { 1 => "a", 2 => "b" }
begin
  m.select! { |k, v| m[3] = "c"; true }
rescue RuntimeError => e
  p e.message
end
p m

# after the loop ends, by a break or a raise, the hash takes new keys again
h.each { |k, v| break }
h[:d] = 4
begin
  h.each { |k, v| raise "out" }
rescue => e
  p e.message
end
h[:e] = 5
def walk(h)
  h.each { |k, v| return k }
end
p walk(h)
h[:f] = 6
p h

# nested iteration of the same hash: the inner end leaves the outer walk on
h2 = { a: 1 }
begin
  h2.each { |k, v| h2.each { |k2, v2| }; h2[:z] = 0 }
rescue RuntimeError => e
  p e.message
end
p h2

# a poly-keyed hash
pp_h = { 1 => :a, "s" => 2.0 }
begin
  pp_h.each { |k, v| pp_h[[1]] = nil }
rescue RuntimeError => e
  p e.message
end
p pp_h

# a receiver that may be an Array or a Hash
x = ARGV.size > 5 ? [[1, 2]] : { a: 1 }
begin
  x.each { |k, v| x[:b] = 2 }
rescue RuntimeError => e
  p e.message
end
p x
