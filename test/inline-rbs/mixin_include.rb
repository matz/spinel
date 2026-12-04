# spinel: not-cruby -- the false annotation is applied and refused
# A method of a module that is mixed in runs as a copy made for each class
# that includes the module, and the signature goes with each copy, as the
# equivalent --rbs signature does. A false one is refused at the call.
module Greeter
  #: (String) -> String
  def twice(n) = n * 2
end

class Pair
  include Greeter
end

p Pair.new.twice(21)
