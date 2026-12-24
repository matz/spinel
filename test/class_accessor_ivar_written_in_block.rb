# A class-side accessor reads the ivar that a block of the class body writes,
# also where the block is one `new` runs.
class A
  class << self
    attr_accessor :v, :last, :title
    attr_reader :a, :b, :word
  end

  Thread.new { @v = 9 }.join
  Hash.new { |h, k| @last = k; h[k] = 1 }[:z]
  Array.new(3) { |i| @title = "n#{i}" }
  Thread.new { @a, @b = 1, 2.5 }.join
  Thread.new { @word ||= +"w" }.join
end

p A.v, A.last, A.title, A.a, A.b, A.word
A.v = nil
A.title = "set"
p A.v, A.title

# (an object's ivar of the name is not the class's)
class B
  class << self; attr_accessor :v; end
  define_method(:keep) { @v = 1 }
  new.instance_exec { @v = 2 }
end

B.new.keep
p B.v
B.v = 3
p B.v

module M
  singleton_class.attr_accessor :seen
  Thread.new { Thread.new { @seen = [1] }.join }.join
end
p M.seen
