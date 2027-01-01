# A private accessor a method's `class << self` gives an object under a builtin
# answers a call of the object's own methods.
class Sz < Array
  def go
    class << self
      attr_accessor :size
      private :size
    end
    @size = 40
    self
  end
  def twice = size * 2
end
a = Sz.new([1, 2])
p a.twice
a.go
p a.twice, a.clone.twice, a.dup.twice, Sz.new([1]).twice
x = [a, 1]
p x[0].clone.twice, x[0].dup.twice
