# A method declared `-> Integer?` answers nil too, which its caller may read:
# `|` on it is true, though its last value is `a.index(v) || -1`. (infer-test:
# --strict-rbs refuses the program or runs it right.)
#: (Integer v) -> void
def low(v)
  puts(v & 1)
end
low([1][0])
#: (Array[Integer] a, bool stop) -> Integer?
def pick(a, stop)
  return nil if stop
  a.index(9) || -1
end
p pick([3], true) | 1
p pick([3], false) | 1
