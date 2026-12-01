# Where a module nests its own Object, `Object::X` names that module's
# constant, so a local written from it holds the nested value, not the
# top-level class of the leaf's name.
module Shadows
  module Object
    Time = 7

    class Clock
      def self.at(n) = "nested-at-#{n}"
    end
  end

  def self.number
    t = Object::Time
    t.succ
  end

  def self.clock
    k = Object::Clock
    k.at(0)
  end
end

p Shadows.number
p Shadows.clock
