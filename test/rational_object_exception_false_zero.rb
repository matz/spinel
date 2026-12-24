class A; def to_r; Rational(3,4); end; end
class B; def to_int; 5; end; end
class C; def to_str; "1/3"; end; end
def t
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
  p r
end
t { Rational(Object.new, exception: false) }
