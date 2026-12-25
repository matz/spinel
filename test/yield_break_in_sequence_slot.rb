# A yield at the end of a parenthesized sequence whose block only breaks has no
# value: whatever slot the sequence feeds takes its nil.
def h
  a = [1]
  a << (Object.new; yield(1))
end
p h { |x| break "s" }
p h { |x| x + 1 }
def g
  a = [1.5]
  a << (Object.new; yield(1))
end
p g { |x| break "s" }
def k
  a = ["x"]
  a << (Object.new; yield(1))
end
p k { |x| break 3 }
def m
  a = [:x]
  a.push((Object.new; yield(1)))
  a
end
p m { |x| break 3 }
def r(a) = a
def n = r((Object.new; yield(1)))
p n { break 7 }
def q
  a = [1]
  a << (p 0; (p 1; yield 5))
end
p q { |x| break "z" }
p q { |x| raise "z" } rescue p $!
def w
  a = [1]
  a.unshift((Object.new; yield(1)))
  a[0] = (Object.new; yield(2))
  a
end
p w { |x| break "u" }
def t = (Object.new; yield(1)).then { |v| p v }
p t { break 1 }
def u
  h = {a: 1}
  h[:b] = (Object.new; yield(1))
  x = (Object.new; yield(1))
  @y = (Object.new; yield(2))
  [x, "a#{(Object.new; yield(3))}"]
end
p u { break "v" }
def v
  x = 1
  x = (Object.new; yield(1))
  s = +"a"
  s << (Object.new; yield(3))
  x + 1
end
p v { break "v" }
def o(&b)
  a = [1]
  a << (Object.new; b.call(3))
end
p o { break "v" }
