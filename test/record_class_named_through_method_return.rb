# A Struct or Data class that reaches a constant through what a method
# answers is named by the constant, as a direct write names it.
def id(v) = v
def twice(v) = id(v)

P = id(Data.define(:x, :y))
p P.name
p P.new(1, 2)
p P

S = twice(Struct.new(:a))
p S.name
p S.new(1)

module Ns
  T = Kernel.then { |_| }.nil? ? id(Struct.new(:b, keyword_init: true)) : nil
end
p Ns::T.name
p Ns::T.new(b: 2)

anon = id(Struct.new(:c))
p anon.name
p anon.new(3).inspect.sub(/0x\h+/, "XX")
