# A def inside a plain begin ... end of a reopened builtin module is the
# module's method, as a def directly in the body is.
module Comparable
  begin def dual3 = "cmp" end
end
puts 1.dual3, "a".dual3
puts Rational(1, 2).dual3
module Enumerable
  begin
    def dual4 = "e"
    def dual5 = to_a.size
  end
end
puts [1].dual4
p (1..4).dual5
