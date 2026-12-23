# A class that extends Enumerable and declares a class-side accessor of an
# Enumerable name in a `class << self` the body runs inside a begin: the
# accessor answers, ahead of Enumerable's method.
class Counter
  extend Enumerable
  begin
    class << self
      attr_accessor :count
    end
  end
  def self.each
    yield 1
    yield 2
  end
end
p Counter.count
Counter.count = 3
p Counter.count, Counter.to_a, Counter.first
