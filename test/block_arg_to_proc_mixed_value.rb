# A block argument `&o` with o held in a value of more than one type:
# a program object is converted through its to_proc, once, when the
# call runs; a Proc, a Method, a Symbol or nil passes as it is.
class T
  def to_proc = proc { |x| x * 2 }
end

class U
  def initialize = @n = 0
  def to_proc
    @n += 1
    k = @n
    proc { |x| x + k * 100 }
  end
end

class Bad
  def to_proc = 5
end

o = [T.new, 1][0]
p [1].map(&o)
p [1, 2, 3].map(&o)

def m = yield(3)
p m(&o)

def takes(&b) = b
p takes(&o).call(4)
p takes(&o).class

u = [U.new, "s"][0]
p [1, 2].map(&u)
p [1, 2].map(&u)

[[T.new, 1][0], [proc { |x| x - 1 }, 1][0], [:succ, 1][0], [5.method(:+), 1][0]].each do |b|
  p [10, 20].map(&b)
end

n = [nil, T.new][0]
p takes(&n)

q = T.new
q = nil if ARGV.size > 99
p [7].map(&q)

begin
  [1].map(&[Bad.new, 1][0])
rescue TypeError => e
  p e.message
end
begin
  [1].map(&[Object.new, T.new][0])
rescue TypeError => e
  p e.message
end
