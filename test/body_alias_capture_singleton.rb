class Parent
  class << self
    def original = 1
    def snapshot
      alias copied original
    end
  end
end
class Child < Parent
end

Parent.snapshot
first = Parent.method(:copied)
p first == Parent.method(:original), first == Child.method(:copied)
class Parent
  def self.original = 2
end
Parent.snapshot
second = Parent.method(:copied)
p first == second, second == Parent.method(:original)
p first.call, second.call, second.original_name, Child.method(:copied).receiver
