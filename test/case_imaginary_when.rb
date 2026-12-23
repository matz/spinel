# spinel: int64
# An imaginary `when` label matches a number only when the two are equal. The
# case statement read a Float or Rational imaginary part as zero, so `when 1.0i`
# matched 0, and its test did not compile for a subject that is a Rational or a
# Complex.

def fimag(n)
  case n
  when 1.0i then :one_f
  when 2ri then :two_r
  when 0.0i then :zero_f
  else :other
  end
end

def show(n)
  case n
  when 1.5i then puts "one and a half"
  when 0ri then puts "zero r"
  else puts "other"
  end
end

p fimag(0), fimag(1), fimag(2)
show(0)
show(1)

# other subjects
r = 0/1r
case r
when 1.0i then puts "one"
when 0i then puts "zero"
end
c = 1i
case c
when 0i then puts "zero"
when 1.0i then puts "one"
end
y = :a
case y
when 0i then puts "zero"
else puts "a Symbol"
end
z = 2**70 - 2**70
case z
when 1i then puts "one"
when 0i then puts "a zero Bignum"
end

# and where the value is used
p(case z when 1i then 1 when 0i then 0 end)
p(case y when 0i then 0 else y end)
p(case nil when 0i then 0 else :nil end)
