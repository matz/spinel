# A mixin lifecycle hook that extends the includer with a module named self-
# relatively -- `base.extend const_get(:ClassMethods)`, the shape
# ActiveSupport::Concern uses, and its twin `base.extend self::ClassMethods` --
# spliced into the includer both reach `base.__send__(:__spinel_cg_ClassMethods)`,
# the compiler's static const_get marker on a now-concrete receiver. Prior to
# this the splice left that as a send the mixin walk could not place, and it was
# refused as a module "named by an expression"; the receiver is a constant, so
# the nested module resolves at compile time -- and two modules each nesting a
# ClassMethods keep their own, picked by the concrete receiver.

module Greetable
  module ClassMethods
    def banner = "GREET"
  end
  def self.included(base)
    base.extend const_get(:ClassMethods)
  end
  def hello = "hi"
end

module Farewellable
  module ClassMethods
    def sign = "BYE"
  end
  def self.included(base)
    base.extend self::ClassMethods
  end
  def bye = "cya"
end

class Foo
  include Greetable
  include Farewellable
end

p Foo.banner
p Foo.sign
p Foo.new.hello
p Foo.new.bye
