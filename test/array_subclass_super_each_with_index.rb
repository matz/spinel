# `super(&b)` of an Array subclass's each_with_index, with a block and without one
class Rows < Array
  def each_with_index(&b) = super(&b)
end

module Indexed
  def each_with_index(&b)
    super(&b)
  end
end
class Included < Array
  include Indexed
end
class Prepended < Array
  prepend Indexed
end

class Bare < Array
  def each_with_index(&b) = super
end

[Rows, Included, Prepended, Bare].each do |k|
  a = k.new([5, 6])
  p a.each_with_index.to_a
  p a.each_with_index.size
  p a.each_with_index.map { |x, i| x * i }
  p a.each_with_index { |x, i| p [x, i] }
end

e = Rows.new(["a", 2.0]).each_with_index
p e.next, e.next
begin
  e.next
rescue StopIteration
  puts "end"
end
none = nil
p Rows.new([1]).each_with_index(&none).to_a
p Rows.new.each_with_index.to_a
