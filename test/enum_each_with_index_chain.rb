class Bag
  include Enumerable
  def initialize(a) = @a = a
  def each
    @a.each { |x| yield x }
  end
end

class Plain
  include Enumerable
  def initialize(a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
end

bag = Bag.new([1, 2, 3])
r = bag.each_with_index.each { |x, i| puts "#{x} #{i}" }
p r.class
plain = Plain.new([4, 5])
p plain.each_with_index.each { |x, i| puts "#{x}:#{i}" }.equal?(plain)
p bag.each_with_index.map { |x, i| x * i }
p bag.each_with_index.to_a
p bag.each_with_index { |x, i| x }.class

class Sub < Plain; end
sub = Sub.new([7, 8])
p sub.each_with_index.each { |x, i| puts "#{x}/#{i}" }.equal?(sub)

module Walks
  include Enumerable
  def each(&b)
    @a.each(&b)
    self
  end
end

class Mixed
  include Walks
  def initialize(a) = @a = a
end
mixed = Mixed.new([9, 10])
p mixed.each_with_index.each { |x, i| puts "#{x}-#{i}" }.equal?(mixed)

class Own
  include Enumerable
  def initialize(a) = @a = a
  def each(&b) = @a.each(&b)
  def each_with_index
    yield :own, 0
    self
  end
end
own = Own.new([1])
p own.each_with_index.each { |x, i| p [x, i] }.class rescue p $!.class
