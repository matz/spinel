# A method the program gives Proc, Regexp, Rational or Complex, called on a
# value of another class: the NoMethodError names that value and the method.
class Proc
  def |(other) = [:proc, other]
  def twice(x) = call(call(x))
end
class Regexp
  def <<(other) = [:regexp, other]
end
class Rational
  def half = self / 2
end
class Complex
  def twice(x) = [:complex, x]
end

def miss
  p yield
rescue NoMethodError => e
  puts e.message
  p e.name, e.receiver
end

double = proc { |x| x * 2 }
["a", :b, 1.5, { k: 1 }, double].each do |v|
  miss { v | 1 }
  miss { v.twice(4) }
end
[/x/, nil, :s, 2r].each do |v|
  miss { v << 3 }
  miss { v.half }
end
miss { [2i, 7].last.twice(1) }
