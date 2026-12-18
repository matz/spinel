# A failed top-level find pattern's message reads the window the match
# scanned: a pin's === runs once per element tried, as in CRuby, for `=>`,
# a case/in with no else, a boxed subject, a typed Array and a class's
# self.===, and a later match binds as before.

class Nine
  attr_accessor :calls
  def initialize = @calls = 0
  def ===(o) = (@calls += 1; o == 9)
end
$k = 0
class NineK
  def self.===(o) = ($k += 1; o == 9)
end

def fail_msg
  yield
  "matched"
rescue NoMatchingPatternError => e
  e.message
end

m = Nine.new
a = [1, 2, 3]
puts fail_msg { a => [*, ^m, *] }
p m.calls

m.calls = 0
puts fail_msg { case a; in [*, ^m, *] then p :no; end }
p m.calls

m.calls = 0
s = [4, 5]
puts fail_msg { case s; in [*, ^m, *] then p :no; end }
p m.calls

m.calls = 0
b = ARGV.size > 5 ? :sym : [7, 8, 1]
puts fail_msg { b => [*, ^m, *] }
p m.calls

m.calls = 0
puts fail_msg { case b; in [*, ^m, *] then p :no; end }
p m.calls

m.calls = 0
puts fail_msg { a => [*, ^m, ^m, *] }
p m.calls

# (a class with its own self.=== gets the subject-only message; only the call count is checked)
p fail_msg { a => [*, NineK, *] }.start_with?("[1, 2, 3]")
p $k

m.calls = 0
c = [1, 9, 2]
c => [*pre, ^m, *post]
p [pre, post, m.calls]

m.calls = 0
d = ARGV.size > 5 ? nil : [3, 9]
case d
in [*pre, ^m, *post] then p [pre, post, m.calls]
end
