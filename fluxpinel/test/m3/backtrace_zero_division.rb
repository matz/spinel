# The backtrace of a division of Integers by 0 has the operator.
def t
  yield
rescue ZeroDivisionError => e
  puts e.message, e.backtrace.map { |l| l[/:\d+:in .*/] }
end

def half(n) = 10 / n

a = 7
z = 0
t { a / z }
t { a % z }
t { half(z) }
t { a.div(z) }
t { a.divmod(z) }
t { (2**70) / z }
p a / 2, a % 2, -a / 2, -a % 2, 0 / a, 0 % a
