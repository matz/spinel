# The subclass is the only reader of the alias on Parent.
class Parent
  class << self
    def original = 1
    def snapshot
      alias copied original
    end
  end
end
class Child < Parent
  def self.copied = 3
end

p Child.method(:copied).super_method.nil?
Parent.snapshot
first = Child.method(:copied).super_method
class Parent
  def self.original = 2
end
p [Child.method(:copied)].first.super_method&.call
Parent.snapshot
p first.original_name, first.call
p [Child.method(:copied)].first.super_method&.call
