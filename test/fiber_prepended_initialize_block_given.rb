# A prepended Fiber#initialize that asks `block_given?` (without yielding)
# observes true when `Fiber.new` is called with a block.
class Fiber
  module Given
    def initialize(**options, &block)
      @given = block_given?
      super(**options, &block)
    end
    attr_reader :given
  end
end
Fiber.prepend(Fiber::Given)
f = Fiber.new { 1 }
p f.given
p f.resume
