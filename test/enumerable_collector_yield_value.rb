# #each's yield is nil where an Enumerable method collects the items
class Box
  include Enumerable
  def each
    r = yield 1
    p r
    self
  end
end
p Box.new.to_a
p Box.new.sort
p Box.new.count(1)
x = [Box.new, [1]][ARGV.size]
p x.to_a
p x.sort
class Pair
  include Enumerable
  def each
    p yield(1, 2)
  end
end
p Pair.new.to_a
# the yield's value has a use while another walk types it by its own block
class Sized
  include Enumerable
  def each
    p yield(1)&.size
    self
  end
end
p Sized.new.first
p Sized.new.include?(9)
p Sized.new.find { false }
p Sized.new.to_a
class Wrapped
  include Enumerable
  def each
    a = yield(1)
    p Array(yield(1)).class, a == nil, a ? 1 : 2, "#{a}"
    self
  end
end
p Wrapped.new.to_a
