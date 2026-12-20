# Hash#values_at with zero arguments and with keys.
require "json"

h = {a: 1, b: 2, c: 3}
p h.values_at
p h.values_at(*[])
p h.values_at(:c, :missing, :a)
p h.values_at { 99 }
p({{a: 1} => 42}.values_at(a: 1))

hf = {a: 1, b: 2}.freeze
v0 = hf.values_at
p [v0, v0.frozen?]
p hf.values_at(:a, :missing)

hd = Hash.new(99)
hd[:a] = 1
p hd.values_at
p hd.values_at(:a, :missing)

hp = Hash.new { |_x, k| k.to_s }
hp[:a] = 1
p hp.values_at
p hp.values_at(:a, :missing)

class SubHash < Hash
  def values_at(*keys)
    super
  end
end

sub = SubHash.new
sub[:a] = 1
sub[:b] = 2
p sub.values_at
p sub.values_at(:b, :missing)

j = JSON.parse('{"a":1,"b":2}')
p j.values_at
p j.values_at("b", "missing")
