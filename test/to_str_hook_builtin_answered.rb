# A to_str a program redefines in a reopened builtin class, at the String
# conversions that do not take it (or take it right): interpolation and
# format call to_s, `<<` and concat append an Integer's codepoint,
# String() calls a Symbol's to_str and Regexp.escape takes its name, and
# String === and a Hash key do not convert, and `==` answers an Array's and
# a Symbol's own false.
class Integer
  def to_str = "I5"
end
class Symbol
  def to_str = "S5"
end
class Array
  def to_str = "A5"
end
i = 65
y = :sy
a = [7]
p "<#{i}> <#{y}> <#{a}>"
p format("%s %s", i, y)
s = +"x"
s << i
s.concat(i)
p s
p String(y)
p Regexp.escape(y)
p String === i
p({"I5" => 1}.key?(i))
p("S5" == y)
p("A5" == a)
