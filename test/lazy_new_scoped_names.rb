# A Lazy or an Enumerator named in a reopening of Enumerator::Lazy is the one its own modules have
module C
  module Shared
    class Lazy
      def initialize(*) = @a = 1
      def to_a = [:own]
    end
  end
end
module C::Shared
  class ::Enumerator::Lazy
    def self.build = C::Shared::Lazy.new([1])
  end
end
module C
  module Shared
    class ::Enumerator::Lazy
      def self.build2 = Lazy
    end
  end
end
p Enumerator::Lazy.build.to_a, Enumerator::Lazy.build2, Enumerator::Lazy.new([1]) { |y, v| y << v + 1 }.to_a
