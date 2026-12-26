# A reopened builtin's instance method may run a block with a class as self:
# the include there is a mixin into Foo, which the class table cannot hold.
module Hook; def self.included(b) = puts("hooked #{b}"); end
class Foo; end
class StandardError
  def mix = Foo.class_eval { include Hook }
end
StandardError.new.mix; p Foo.include?(Hook)
