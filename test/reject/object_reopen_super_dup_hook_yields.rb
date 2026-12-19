# spinel: reject-unsupported: super in a reopened dup is not supported when a class's initialize_copy yields
class Foo
  attr_accessor :v
  def initialize = @v = 1
  def initialize_copy(o)
    yield if block_given?
    @v = 99
  end
end
class Object
  def dup = super
end
p Foo.new.dup.v
