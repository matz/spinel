# A write whose parenthesized value writes a temp whose own value writes
# another, the shape method_missing's split gives `acc = ((acc << 6) | v) &
# 0xFFFF` (Base64.strict_decode64 in a program with a method_missing). The
# targeted pass typed the outer temp from the inner one still reset, so
# `acc` went from an Integer to boxed and back every round, and the
# fixpoint ran to its 128-round cap.
def mix(vals)
  acc = 0
  vals.each do |val|
    acc = (t2 = (t5 = acc << 6
                 t5 | val)
           t2 & 0xFFFF)
  end
  acc
end

p mix([1, 2])
p mix(ARGV.empty? ? [3] : [nil])
