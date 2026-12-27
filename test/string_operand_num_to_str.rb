# a Rational converts through the to_str the program gives it, as a pattern
# and as an operand; a Complex, which has none, stays a TypeError
class Rational
  def to_str = "b"
end
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { "abc".partition(1r) }
t { "abc".rpartition(1r) }
t { "abcb".split(1r) }
t { "abcb".split(1r, 2) }
t { "abc".sub(1r, "x") }
t { "abcb".gsub(1r, "x") }
t { "abc" + 1r }
t { "abc".include?(1r) }
t { "abc".partition(1i) }
t { "abc".split(1i) }
t { "abc".sub(1i, "x") }
t { "abc".include?(1i) }

# the same through values whose class only the run time knows
[1r, 1i, "c"].each do |x|
  t { "abcb".partition(x) }
  t { "abcb".split(x, 2) }
  t { "abcb".gsub(x, "z") }
  t { "abcb".gsub(x) { |m| m.upcase } }
  t { "abcb".scan(x) }
  t { "abcb".match?(x) }
  t { "abcb" + x }
  t { "abcb".tr(x, "z") }
end
