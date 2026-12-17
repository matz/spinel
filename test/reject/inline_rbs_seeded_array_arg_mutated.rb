# a seeded Array[Integer] parameter the method mutates, reached by a general Array: the copy would hide the append from the caller
class Base
  #: (Array[Integer]) -> Integer
  def take(kinds)
    kinds << 3
    kinds.size
  end
end
def kinds_of(raw)
  out = []
  raw.each { |x| out << x }
  out
end
raw = [1, 2]
raw << "x" if raw.empty?
x = kinds_of(raw)
p Base.new.take(x)
p x.size
