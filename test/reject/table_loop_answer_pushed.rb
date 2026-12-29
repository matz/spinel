# An iteration answers the table itself, so a push onto its answer
# adds an entry the literal does not show: a loop over the table that defines
# methods is refused.
class C
  T = [:a]
  T.each { |k| k } << :b
  T.each { |n| define_method(n) { n } }
end
p C.new.b
