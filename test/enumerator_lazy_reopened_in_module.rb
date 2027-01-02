# Lazy in the class reopened inside a module that has an Enumerator, or a Lazy, of its own
module Outer
  class Enumerator
    Lazy = 17
  end
  class ::Enumerator::Lazy
    def self.marker = Lazy
  end
end
l = ::Enumerator::Lazy.new([1]) { |y, v| y << v }
p l.class.marker

module Other
  Lazy = 17
  class ::Enumerator::Lazy
    def self.outer_marker = Lazy
  end
end
l = ::Enumerator::Lazy.new([1]) { |y, v| y << v }
p l.class.outer_marker
