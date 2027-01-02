# An Enumerator of the program's own around a class Enumerator::Lazy
module Outer
  class Enumerator
    class Lazy < Enumerator; end
  end
  class Enumerator::Lazy
    def self.marker = Lazy
  end
end
l = ::Enumerator::Lazy.new([1]) { |y, v| y << v }
p l.to_a
p Outer::Enumerator::Lazy.marker
