# Float#divmod checks a zero divisor first: NaN or an infinity divided by
# zero is ZeroDivisionError, as CRuby raises, not the FloatDomainError of
# the quotient it never computes.
def any(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

t { Float::NAN.divmod(0) }
t { Float::NAN.divmod(0.0) }
t { Float::INFINITY.divmod(0) }
t { (-Float::INFINITY).divmod(-0.0) }
t { Float::NAN.divmod(1) }
t { 1.0.divmod(Float::NAN) }
t { Float::INFINITY.divmod(2) }
t { 7.5.divmod(2) }
t { any(Float::NAN).divmod(any(0)) }
t { any(Float::INFINITY).divmod(any(0.0)) }
t { any(Float::NAN).divmod(any(3)) }
