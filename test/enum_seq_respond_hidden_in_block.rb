# A hiding word in a block that class_eval runs, inside a lambda, beside
# a reopening of Enumerable that only adds: respond_to? on a step
# sequence in a boxed slot sees that map is private.
module Enumerable
  def twice = 2
end
-> { Enumerator.class_eval { private :map } }.call
p [(1..10).step(3), 1][0].respond_to?(:map)
