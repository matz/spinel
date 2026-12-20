# Until the undef succeeds the reader is callable. Afterwards neither
# a direct call nor respond_to? may fall through to the parent's reader.
class Parent
  attr_reader :value
end
class Child < Parent
  attr_reader :value
  def initialize
    @value = 42
  end
  if ARGV.empty?
    def first = 1
  end
end
obj = Child.new
p obj.value
begin
  class Child
    undef first, value
  end
rescue NameError => e
  p e.name
end
p obj.respond_to?(:value)
begin
  p obj.value
rescue NoMethodError => e
  p e.name
end

# The includer uses the module's cell even when the parent has no
# version cell of its own.
class Base
  attr_reader :item
end
module Slot
  attr_reader :item
  if ARGV.empty?
    def other = 2
  end
end
class Holder < Base
  include Slot
end
begin
  module Slot
    undef other, item
  end
rescue NameError => e
  p e.name
end
p Holder.new.respond_to?(:item)
begin
  p Holder.new.item
rescue NoMethodError => e
  p e.name
end
