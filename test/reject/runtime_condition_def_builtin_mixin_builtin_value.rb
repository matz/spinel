# spinel: reject-subclass: a def under a condition only the run time decides, of a name another method answers
# A def under a run-time condition in a reopening of a builtin module
# (Comparable), of a name Object's def answers too, called on a builtin's
# value whose class includes the module (a Rational): the module's entries
# go to the program's classes that include it, so the call is refused
# (CRuby: "cmp" when the branch ran, "obj" when it did not).
class Object; def dual3 = "obj"; end
module Comparable
  def dual3 = "cmp" if ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
end
p 1r.dual3
