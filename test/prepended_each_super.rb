module AryEach
  def each(*a, &b) = [:each, super]
  def reverse_each(*a, &b) = [:reverse_each, super(*a, &b)]
  def each_index(&b) = [:each_index, super]
  def each_with_index(*a, &b) = [:each_with_index, super(*a, &b)]
end

module AryIndexSplat
  def each_index(*a, &b) = [:splat, super(*a, &b)]
end

module HashEach
  def each(*a, &b) = [:each, super]
  def each_with_index(*a, &b) = [:each_with_index, super(*a, &b)]
  def each_key(&b) = [:each_key, super(&b)]
  def each_value(*a, &b) = [:each_value, super]
end

class Array; prepend AryEach; end
class Hash; prepend HashEach; end

def shown(r)
  r.is_a?(Array) && r[1].respond_to?(:next) && !r[1].is_a?(Array) ? [r[0], :enumerator] : r
end

ary = [3, 1]
p ary.each { |v| p v }
p ary.reverse_each { |v| p v }
p ary.each_index { |i| p i }
p ary.each_with_index { |v, i| p [v, i] }
p shown(ary.each)
p shown(ary.reverse_each)
p shown(ary.each_index)

h = { 1 => 2, 3 => 4 }
p h.each { |k, v| p [k, v] }
p h.each_with_index { |kv, i| p [kv, i] }
p h.each_key { |k| p k }
p h.each_value { |v| p v }
p shown(h.each)
p shown(h.each_key)

class Array; prepend AryIndexSplat; end
p ary.each_index { |i| p i }

def keys_of(o, &b) = o.each_key(&b)
[[7], 8].each do |o|
  p keys_of(o) { |k| p k }
rescue NoMethodError
  p :nomethod
end
