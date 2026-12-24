class A; def to_c; Complex(1,2); end; end
class B; def to_int; 5; end; end
def t
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
  p r
end
t { Complex(Rational(1,2), 1.5) }
