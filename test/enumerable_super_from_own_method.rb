# A class's own method of an Enumerable name whose super reaches Enumerable's.

class Bag
  include Enumerable
  def initialize(a); @a = a; end
  def each(&blk)
    @a.each(&blk)
    self
  end

  def each_with_index(&blk)
    super(&blk)
  end

  def map(&blk)
    super(&blk)
  end
end

class Yielder
  include Enumerable
  def initialize(a); @a = a; end
  def each
    @a.each { |x| yield x }
  end

  def each_with_index
    super
  end

  def map
    super { |x| yield(x) + 1 }
  end
end

class Base
  include Enumerable
  def initialize(a); @a = a; end
  def each(&blk)
    @a.each(&blk)
    self
  end
end

class Sub < Base
  def map(&blk)
    super(&blk)
  end
end

Bag.new([1, 2]).each_with_index { |x, i| p [x, i] }
p Bag.new([1, 2]).map { |x| x * 2 }
Yielder.new([3, 4]).each_with_index { |x, i| p [x, i] }
p Yielder.new([3, 4]).map { |x| x * 2 }
p Sub.new([5, 6]).map { |x| x * 3 }

class Joiner
  include Enumerable
  def each
    yield 1
    yield 2
  end

  def join
    super(",")
  rescue NoMethodError => e
    e.message
  end
end

puts Joiner.new.join
