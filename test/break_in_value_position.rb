# A `break` an expression holds leaves the iteration from there: the arm
# of a value-position if, or a block's last expression. A `return` there
# leaves the method the same way.
a = ['a', 'b', 'c', 'd']
b = a.map { |i|
  if i == 'c'
    break 0
  else
    i + '!'
  end
}
p b
c = a.map { |i| i == 'b' ? (break ["x"]) : i.upcase }
p c
p(['a', 'b', 'c'].bsearch { |v| break })
p(['a', 'b', 'c'].bsearch { |v| break 1234 })
p(['a', 'b', 'c'].bsearch { |v| break 'hi' })
seen = []
r = [1, 2, 3, 4].each { |x|
  seen << x
  if x > 2
    break x * 10
  else
    x
  end
}
p r
p seen
n = 0
v = loop do
  n += 1
  n > 3 ? (break n) : n
end
p v
p(a.map { |i| i == 'z' ? (break 1) : i })

def ret_in_rescue_arm(c)
  x = begin; c ? (return :r) : 2; rescue; 3; end
  x
end
def bare_ret_in_rescue_arm(c)
  x = begin; c ? (return) : 2; rescue; 3; end
  x
end
p ret_in_rescue_arm(true), ret_in_rescue_arm(false)
p bare_ret_in_rescue_arm(true), bare_ret_in_rescue_arm(false)
