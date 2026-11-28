# A multiple assignment reads a setter's or index target's receiver before
# its right side, so a constant the right side writes again is the old
# object the target was read from.
$VERBOSE = nil
class Box
  attr_accessor :value
end
module Holder
  TARGET = Box.new
  module Inner
    SLOT = Box.new
  end
end
class Config
  class << self
    attr_accessor :level
  end
end

old = Holder::TARGET
Holder::TARGET.value, tail = (Holder::TARGET = Box.new; 5), 9
p old.value, Holder::TARGET.value, tail

old_slot = Holder::Inner::SLOT
Config.level, Holder::Inner::SLOT.value = 1, (Holder::Inner::SLOT = Box.new; 2)
p Config.level, old_slot.value, Holder::Inner::SLOT.value

prev, Config.level = Config.level, 8
p prev, Config.level
