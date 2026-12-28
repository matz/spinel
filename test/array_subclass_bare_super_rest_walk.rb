# A bare super in an Array subclass's method with a rest parameter: with a block
# or without one, the walk is the Array's
class Bare < Array
  def each_with_index(*a) = super
  def each_entry(*) = super
end
bare = Bare.new([5, 6])
p bare.each_with_index { |x, i| p [x, i] }.class
p bare.each_with_index.to_a
p bare.each_with_index { |x, i| break x + i }
p bare.each_entry { |x| p x }.class
begin
  bare.each_with_index(1) { |x| p x }
rescue ArgumentError => e
  puts e.message
end
