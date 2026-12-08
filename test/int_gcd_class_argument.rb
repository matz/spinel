# Integer#gcd, #lcm and #gcdlcm given a Class or a Module raise TypeError, and
# a method that tests its argument with is_a?(Integer) takes the other arm for
# a Class argument
def t
  yield
rescue => e
  [e.class, e.message]
end

class Foo; end

p t { 12.gcd(String) }
p t { 12.lcm(Foo) }
p t { 12.gcdlcm(Comparable) }
p t { 12.gcd(Integer) }
p t { -12.gcd(18) }
p t { 4.lcm(6) }
p t { 4.gcdlcm(6) }

[:gcd, :lcm, :gcdlcm].each do |n|
  p t { 12.send(n, 18) }
end

def twice(x)
  if x.is_a?(Integer)
    x * 2
  elsif x.is_a?(Float)
    x * 2.0
  else
    :other
  end
end

p twice(3)
p twice(1.5)
p twice(String)
p twice(Foo)
p twice(Comparable)
