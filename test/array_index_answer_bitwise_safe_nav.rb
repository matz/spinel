# A safe-navigation call of an Integer operator answers nil for a nil
# receiver (`n&.+(1)`), so a typed Array's index answer that is nil
# reaches the bit operation after it and answers as nil does
# (an_int_nil_sensitive_use keeps it boxed).
a = [1, 2]
n = a.index(9)
s = n&.+(1)
p(s | 1)
