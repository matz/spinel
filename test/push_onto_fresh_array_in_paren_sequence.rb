# A push or concat onto a fresh typed Array that is the last statement of
# `(a; b)` widens it for an element of another kind, as a bare one does
p(("e".dup; "a b".split) << 1)
p((Object.new; [1, 2].map { |x| x }) << 1.5)
p((Object.new; [1, 2].map { |x| x }).push("s"))
p((Object.new; [1, 2].map { |x| x }).concat([1.5], ["t"]))
x = (1; [3.5].map { |v| v })
p x.concat([1])
