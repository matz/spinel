# A method whose value is an `&&` answers the left operand's nil when it
# is nil (`a.index(2) && 1`): a bit operation on its answer can meet a
# typed Array's index answer that is nil, and answers as nil does
# (an_int_nil_sensitive_use keeps it boxed).
def pick(a) = a.index(2) && 1

def pick_ret(a)
  return a.index(3) && 2 if a.size > 0
  4
end

p(pick([1]) | 1)
p(pick([2]) | 4)
p(pick_ret([1]) ^ 1)
