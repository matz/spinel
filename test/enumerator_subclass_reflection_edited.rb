# A program that takes a method away from Enumerator: the subclasses'
# tables do not answer for it.
class Enumerator
  undef_method :with_index
end
s = (1..10).step(3)
p s.class.method_defined?(:with_index)
p Enumerator.product([1]).class.method_defined?(:with_index)
p [s, 1].map { |x| x.respond_to?(:with_index) }
p s.class.ancestors.include?(Enumerable), s.is_a?(Enumerator)
