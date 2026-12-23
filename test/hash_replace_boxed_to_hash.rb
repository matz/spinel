# Hash#replace converts an object argument with its #to_hash when that
# answers a boxed Hash: of the receiver's kind, of another, nil or no Hash.
class W
  def initialize(h) = @h = h
  def to_hash = @h
end
hs = [{z: 2}, {"b" => 3}]
h = {a: 1}
p((h.replace(W.new(hs[0])) rescue $!.class), h)
h2 = {a: 1}
p((h2.replace(W.new(hs[1])) rescue $!.class), h2)
hs = [{z: 2}, {"b" => 3}, nil, 5]
4.times do |i|
  h = {a: 1}
  r = (h.replace(W.new(hs[i])) rescue $!.message)
  p r, h
end
h = {a: 1}
s = +"ab"; p s.replace("cd"), [1].replace([2, 3])
h = {q: 1}; h.default = 7; h.replace(W.new({r: 2})); p h, h[:x]
p((({a: 1}).replace(Object.new) rescue $!.class))
