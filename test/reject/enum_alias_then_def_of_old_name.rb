# The alias keeps the builtin each_slice, which a later def of it in the module replaces. (CRuby prints [1] and [2].)
module Enumerable
  alias slices each_slice
end
module Enumerable
  def each_slice(n) = :mine
end
[1, 2].slices(1) { |x| p x }
