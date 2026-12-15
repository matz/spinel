# OpenStruct#delete_field: the member leaves and its value is the answer;
# NameError for a name that is no member, or the block's answer.
require "ostruct"
o = OpenStruct.new(a: 1, b: "two", c: nil)
p o.delete_field(:a)
p o.a, o.respond_to?(:a), o.to_h
p o.delete_field("b")
p o
p o.delete_field(:c)
p o.to_h, o.respond_to?(:c)
begin
  o.delete_field(:zz)
rescue NameError => e
  p e.class, e.message, e.name
end
p o.delete_field(:zz) { :dflt }
p o.delete_field(:zz) { |k| k }
o.x = 5
p o.delete_field(:x) { 0 }
o[:y] = 7
p o.delete_field(:y), o.y
o.freeze
begin
  o.delete_field(:q) { 1 }
  o.z = 1
rescue => e
  p e.class
end
o = OpenStruct.new(a: 1, b: 2, c: 3, d: 4)
o.freeze
begin
  o.delete_field(:a)
rescue FrozenError => e
  p e.class, e.message
end
begin
  o.delete_field(:zz) { 1 }
rescue FrozenError => e
  p e.class, e.message
end
def drop(os, k) = os.delete_field(k)
q = OpenStruct.new(a: 1, b: 2, c: 3, d: 4)
p drop(q, :a), drop(q, "b"), q
q.delete_field(:c)
p q
p q.delete_field(:d), q
w = OpenStruct.new(m: 1)
n = 0
p w.delete_field(:m) { n += 1 }, w.delete_field(:m) { n += 1 }, n
p w.delete_field(:m) { |*a| a }
begin
  w.delete_field(:gone)
rescue NameError => e
  p e.class, e.message, e.name, e.is_a?(NoMethodError)
end
w.t = "s"
p w.delete_field(:t).upcase
h = OpenStruct.new
h[:k] = [1, 2]
p h.delete_field(:k).size, h.to_h
kk = [:u, "v", 3]
z = OpenStruct.new(u: 1, v: 2)
p z[kk[0]], z[kk[1]]
p z.delete_field(kk[1]), z
begin
  z.delete_field(kk[2])
rescue NoMethodError => e
  p e.message
end
