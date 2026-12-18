# a seeded Array[Integer] parameter the method mutates through a local it assigns it to, reached by a general Array: the copy would hide the append from the caller
class Base
  #: (Array[Integer]) -> Integer
  def take(kinds)
    a = kinds
    a << 3
    kinds.size
  end
end
class A < Base; end
class B < Base; end
def kinds_of(raw)
  out = []
  raw.each { |x| out << x }
  out
end
raw = [1, 2]
raw << "x" if raw.empty?
x = kinds_of(raw)
[A.new, B.new].each { |r| p r.take(x) }
p x.size
