# A class method defined in a plain begin of a class body that extends
# Enumerable (written there or by an included hook) reaches Enumerable's
# methods on self, as one written straight in the body does.
module M
  def self.included(base)
    base.class_eval do
      extend Enumerable
    end
  end
end
class A
  include M
  def self.each
    yield 4
    yield 5
  end
  begin def self.total = sum end
end
p A.total

class B
  extend Enumerable
  def self.each
    yield 1
    yield 2
  end
  begin
    def self.doubled = map { |x| x * 2 }
    begin
      def self.biggest = self.max
    end
  end
end
p B.doubled, B.biggest
