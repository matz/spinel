module Comparable
  def a = [self.class.superclass, self.class.include?(Comparable), self.class.ancestors.include?(Comparable)]
end
p Rational(3, 4).a
p Time.at(0).a
