# a class of the program's own named Enumerator answers its own produce
module Own
  class Enumerator
    def self.produce = yield(3)
  end
  p Enumerator.produce { |x| x + 1 }
end

# ...also where `produce` is an alias of another method
module Aliased
  class Enumerator
    class << self
      def mk(*a, **k) = [a, k, yield(3)]
      alias produce mk
    end
  end
  p Enumerator.produce { |x| x.to_i + 1 }
end

# ...and where the class is opened by a path
module Pathed; end
class Pathed::Enumerator
  def self.method_missing(n, *a, **k) = [n, a, k]
end
module Pathed
  p Enumerator.produce { |x| x.to_i + 1 }
end

# ...and where Enumerator is a constant of the program's, `::Enumerator` included
module Taken
  def self.method_missing(n, *a, **k) = [n, a, k]
end
Enumerator = Taken
p ::Enumerator.produce { 42 }
