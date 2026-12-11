# A prepended Fiber#initialize that can return before calling `super` would
# leave the Fiber uninitialized in CRuby (raising FiberError on resume), so
# desugar_fiber_prepended_init must decline it and let the compiler refuse.
class Fiber
  module SkipInit
    def initialize(skip: false, &b)
      p block_given?
      return if skip
      super(&b)
    end
  end
end
Fiber.prepend(Fiber::SkipInit)
p Fiber.new(skip: true) { 7 }.resume
