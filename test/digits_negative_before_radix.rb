# spinel: int64
# Integer#digits checks the receiver before the radix: a negative receiver
# is Math::DomainError whatever the radix, as CRuby does, and a radix below
# 2 on a non-negative one is ArgumentError.
def pass(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

t { pass(-1).digits(pass(1)) }
t { pass(-2147483649).digits(pass(0)) }
t { pass(-5).digits(pass(-3)) }
t { pass(5).digits(pass(1)) }
t { pass(5).digits(pass(-3)) }
t { pass(-9223372036854775808).digits(pass(1)) }
t { pass(-18446744073709551616).digits(pass(1)) }
t { pass(-18446744073709551616).digits(pass(-2)) }
t { pass(18446744073709551616).digits(pass(1)) }
t { pass(18446744073709551616).digits(pass(-2)) }
t { pass(18446744073709551616).digits(pass(65536)) }
t { pass(400).digits(pass(7)) }

# a boxed receiver and radix
def any(x) = x
any("s")
t { any(-1).digits(any(1)) }
t { any(-18446744073709551616).digits(any(0)) }
t { any(-18446744073709551616).digits(any(-2)) }
t { any(18446744073709551616).digits(any(1)) }
t { any(7).digits(any(1)) }
t { any(255).digits(any(16)) }
