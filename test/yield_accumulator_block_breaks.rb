# A block whose tail is a break, spliced where an accumulator takes the
# yield's value: the break leaves the call, and the accumulator is not widened.
def f
  acc = 0
  acc += yield(1)
  acc
end

def g
  s = +""
  s << yield(1)
  s
end

def h
  t = 0.0
  [1, 2, 3].each { |i| t += yield(i) }
  t
end

p f { |x| break 7 }
p f { |x| break }
p f { |x| y = x * 2; break y + 1 }
p f { |x| break "s" }
p f { |x| x + 1 }
r = f { |x| break x + 40 }
p r
q = f { |x| break } || :none
p q
p g { |x| break 5 }
p g { |x| "v#{x}" }
p h { |i| break i * 10 if i == 2; i.to_f }
p h { |i| i.to_f }
p([1, 2].each.sum { |x| break 7 })
p((1..3).sum { |x| break x + 8 })
p((1..3).sum { |x| x })
