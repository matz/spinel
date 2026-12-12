# instance_method of a class held in a variable (a top-level ivar, an ivar
# of an object, a local) gives an UnboundMethod that binds and calls; a
# module's method its class includes is found through the class.
require "delegate"

module NS
  module Extra
    def extra = :cheese
    def extra_protected = :baz
    protected :extra_protected
    def extra_private = :bar
    private :extra_private
  end

  class Foo
    include Extra
  end

  class Simple
    def pub = :foo
  end

  class DC < Delegator
    include Extra
    def initialize(obj) = (@obj = obj)
    def __getobj__ = @obj
    def __setobj__(o) = (@obj = o)
  end
end

@klass = NS::Foo
m = @klass.instance_method(:extra)
p m.bind(NS::Foo.new).call

@dklass = NS::DC
@dobj = @dklass.new(NS::Simple.new)
p @dklass.instance_method(:extra).bind(@dobj).call
p @dklass.instance_method(:extra_protected).bind(@dobj).call
p @dklass.instance_method(:extra_private).bind(@dobj).call

class Holder
  def set = (@k = NS::Foo)
  def capture = @k.instance_method(:extra)
end
h = Holder.new
begin
  h.capture
rescue NoMethodError => e
  p e.class
end
h.set
p h.capture.bind(NS::Foo.new).call

k = NS::Foo
p k.instance_method(:extra).bind(NS::Foo.new).call
