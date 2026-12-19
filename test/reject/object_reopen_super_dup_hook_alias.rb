# spinel: reject-unsupported: super in a reopened dup is not supported when a class's initialize_copy yields
class Object
  def dup = super
end
class Foo
  alias copy dup
  def initialize_copy(o)
    yield
  end
end
Foo.new.copy
