# each_with_index on a class that has Enumerable from its superclass or
# through a module: it raised NoMethodError, with and without a block, while a
# class whose own body includes Enumerable answered it.
class Node
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each
    @xs.each { |x| yield x }
    self
  end
end

class Sub < Node; end
class SubSub < Sub; end

module Walk
  include Enumerable
end

class Via
  include Walk
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
end

class Own < Node
  def each_with_index = :own
end

[Sub.new(4, 2), SubSub.new(4, 2)].each { |o| o.each_with_index { |x, i| p [x, i] } }

s = Sub.new(4, 2)
r = s.each_with_index { |x, i| p [x, i] }
p r.equal?(s)
p SubSub.new(5).each_with_index { |x, i| p [x, i] }.class
v = Via.new(7, 8)
p v.each_with_index { |x, i| p [x, i] }.equal?(v)

p s.each_with_index.to_a
p v.each_with_index.map { |x, i| x * i }
p s.send(:each_with_index) { |x, i| p [i, x] }.class
p Own.new(1).each_with_index

s.each_with_index { |x, i| break p(i) if x == 2 }

# the Enumerator's size is the receiver's, asked when it is; nil without one
class Sized < Node
  def size = (puts "asked"; 3)
end
e = Sized.new(4, 2).each_with_index
p e.next
p e.size
p Sub.new(4, 2).each_with_index.size

# ...and for a class whose own body includes Enumerable
class Direct
  include Enumerable
  def each = yield(6)
end
class SizedDirect < Object
  include Enumerable
  def each = yield(6)
  def size = 1
end
p Direct.new.each_with_index.size
d = SizedDirect.new.each_with_index
p d.size
p d.to_a

# a size that raises raises
class Broken < SizedDirect
  def size = [].nosuch
end
begin
  Broken.new.each_with_index.size
rescue NoMethodError => e
  puts e.message
end
