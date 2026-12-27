# Integer#===, String#=== and Symbol#=== of an Array or a Hash are false,
# also where the program gives Kernel a === of its own.
module Kernel
  def ===(o) = false
end
def t(v) = (puts "t"; v)
a = [1]
p 2 === [1], 2 === a, 2.5 === [1.5], "a" === ["a"], :a === [:a]
p 2 === {a: 1}, t(2) === t([1]), true === [true]
