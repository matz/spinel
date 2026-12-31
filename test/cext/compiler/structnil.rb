require_relative "structnil"

class StructNil::Pair
  def initialize
    self.key = :initialized
  end
end

p StructNil::Pair.new.key
first = StructNil.blank
second = StructNil.blank
p first.class, first.to_a
first.key = :a
first.value = 7
p first.to_a, second.to_a
