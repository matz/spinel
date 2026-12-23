# A program that reaches refinements through `::ObjectSpace` (a qualified
# constant path): the refinement is refused.
module M
  refine Integer do
  end
end
p ::ObjectSpace.each_object(::Refinement).map(&:target)
