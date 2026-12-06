# spinel: int64
# Integer.sqrt of a negative Bignum is the domain error a negative Integer
# raises.
def pass(x) = x

[-9223372036854775809, -18446744073709551616].each do |n|
  begin
    p Integer.sqrt(pass(n))
  rescue Math::DomainError => e
    p [e.class, e.message]
  end
end
begin
  p Integer.sqrt(-18446744073709551616)
rescue Math::DomainError => e
  p [e.class, e.message]
end
p Integer.sqrt(pass(18446744073709551616))
