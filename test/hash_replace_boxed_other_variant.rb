def pick(n) = n == 0 ? Hash.new(7) : (n == 1 ? { z: 9 } : 5)
h = { a: 1 }
h.replace(pick(0))
p h, h.default, h[:q]
h.replace(pick(1))
p h, h.default
begin
  h.replace(pick(2))
rescue TypeError => e
  p e.message
end
s = { "k" => "v" }
s.replace(Hash.new("d"))
p s, s["none"]
