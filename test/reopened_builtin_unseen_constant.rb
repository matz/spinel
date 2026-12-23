# A constant the program writes under a computed name, or from a String.
class Float
  module Looped
    [:MAX].each { |n| const_set(n, 5) }
    def self.f = MAX
  end
  module Text
    class_eval "MIN = 6"
    def self.f = MIN
  end
end
p Float::Looped.f, Float::Text.f
