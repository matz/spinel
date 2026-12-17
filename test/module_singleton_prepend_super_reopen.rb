# A prepended method's super must see the module's singleton method
# in effect at the call, including when arguments are forwarded.
module Source
  def self.value(n) = n + 1
end

module Wrapper
  def value(n) = super(n * 2)
end

module Forwarder
  def value(n) = super
end

Source.singleton_class.prepend(Wrapper)
Source.singleton_class.prepend(Forwarder)
p Source.value(3)
module Source
  def self.value(n) = n + 2
end
p Source.value(3)
