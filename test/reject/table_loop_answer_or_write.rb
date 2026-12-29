# An iteration answers the table itself, so an `||=` on its answer
# adds an entry the literal does not show: a loop over the table that defines
# methods is refused.
class C
  T = { a: 1 }
  T.each { |k, v| v }[:b] ||= 2
  T.each { |n, v| define_method(n) { v } }
end
p C.new.b
