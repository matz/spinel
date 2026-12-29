# The same where a multiple assignment writes it.
class Kept
  T = { a: [1] }.freeze
  T.each { |name, value| define_method(name) { value } }
end
Kept::T, other = { a: [2] }.freeze, 1
p Kept.new.a, other
