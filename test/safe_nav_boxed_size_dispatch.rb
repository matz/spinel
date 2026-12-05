# size and length through &. on a boxed receiver dispatch by the value's
# class, as the plain call does: a program class's own method, a class
# method, Integer#size, and NoMethodError where the class has none.

class Keys
  def self.size = :cls_size
  def self.length = :cls_len
end

class Inst
  def size = :inst_size
  def length = :inst_len
end

vals = [Keys, Inst.new, 5, [1, 2], "str", { a: 1 }, nil, 1.5]

# Integer#size is 8 on a 64-bit build and 4 on a 32-bit build.
vals.each do |v|
  r = v&.size
  p(v.is_a?(Integer) ? r.is_a?(Integer) : r)
rescue NoMethodError => e
  p e.class
end

vals.each do |v|
  p v&.length
rescue NoMethodError => e
  p e.class
end

p(vals.map do |v|
  r = v.respond_to?(:size) ? v&.size : :none
  v.is_a?(Integer) ? r.is_a?(Integer) : r
end)
p [[1], "ab", nil].map { |v| v&.length }
