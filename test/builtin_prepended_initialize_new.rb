# A module prepended to a builtin class runs its initialize on `new`,
# including side effects, `super` into the builtin's initialize, and
# subsequent mutations on `self`.
module Loud
  def initialize(*a)
    $seen = a
    super
    push(:added)
  end
end
Array.prepend(Loud)
p Array.new(2, 0)
p $seen
