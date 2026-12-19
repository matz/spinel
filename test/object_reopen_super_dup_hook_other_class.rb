# A class whose initialize_copy yields, reached only through send, does not
# stop a reopened Object#dup that calls super from being used on another class.

class Foo
  attr_accessor :v

  def initialize = @v = 1

  def initialize_copy(o)
    yield if block_given?
    @v = 99
  end
end

class Bar
  attr_accessor :n

  def initialize = @n = 4
end

class Object
  def dup = super
end

f = Foo.new
f.send(:initialize_copy, Foo.new) { puts "blk" }
p f.v
p Bar.new.dup.n
