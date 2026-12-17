# The caller and initialize share the array forwarded by self.new.
class Base
  def self.new(a, b) = super

  def initialize(first, second)
    first << :added
    @pair = [first, second]
  end

  attr_reader :pair
end

values = [1]
obj = Base.new(values, "two")
p obj.pair, values
