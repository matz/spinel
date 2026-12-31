# A method made of a Kernel method runs as Kernel's where the program has a `raise`, `empty?` or `bind_call` of its own.
class UnboundMethod
  def bind_call(*a) = [:mine, a]
end
class Target
  define_method(:call_it, Kernel.instance_method(:send))
  define_method(:call_public, Kernel.instance_method(:public_send))
  define_method(:kind, Kernel.instance_method(:class))
  define_method(:hold, Kernel.instance_method(:tap))
  def raise(*) = fail(TypeError, "custom")
  def key(*a) = [:key, a]
end
t = Target.new
%i[call_it call_public].each do |m|
  t.__send__(m)
rescue => e
  p e.class, e.message
end
begin
  t.raise(1)
rescue => e
  p e.class, e.message
end
p t.call_it(:key, 2), t.kind, t.hold { }.equal?(t)

module Loud
  def raise(*a) = p([:loud, a])
end
class Mixed
  include Loud
  define_method(:call_it, Kernel.instance_method(:send))
end
begin
  Mixed.new.call_it
rescue => e
  p e.class, e.message
end
Mixed.new.raise(3)
