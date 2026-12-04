# key? and has_key? on a boxed value where the program reopens Array with
# key?, and an Array subclass defines both: a Range raises NoMethodError,
# the Array calls the reopening, the subclass calls its own methods
class Array
  def key?(x) = include?(x)
end
class Bag < Array
  def key?(x) = :own
  def has_key?(x) = :own2
end
v = [[1, 2], (1..3), Bag.new([1]), { 1 => 2 }, "s"]
v.each do |o|
  p((o.key?(2) rescue $!.class))
  p((o.has_key?(1) rescue $!.class))
end
