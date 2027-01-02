# ...and not one of another module whose last name is the same
module A
  module Shared
    Lazy = 17
  end
end
module B
  module Shared
    class ::Enumerator::Lazy
      def self.build
        Lazy.new([1]) { |y, v| y << v }
      end
    end
  end
end
p Enumerator::Lazy.build.to_a
