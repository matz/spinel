# A prepended initialize with parameters and defaults of its own, whose bare
# `super` hands them to Array's: the filled Array is what self takes over.
module Pair
  def initialize(n = 2, f = :v)
    super
    push(:added)
  end
end
Array.prepend(Pair)
p Array.new
p Array.new(1)
p Array.new(3, :w)
