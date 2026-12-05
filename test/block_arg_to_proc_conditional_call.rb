# &x converts x once where the call runs: the right side of a && or a ||
# that does not run converts nothing, and nor does a `&.` call on nil
# (its receiver read once).
class Array
  def to_proc
    puts "to_proc #{inspect}"
    proc { |x| [first, x] }
  end
end
class Integer
  def to_proc
    puts "int to_proc #{self}"
    proc { |x| x * self }
  end
end
class Conv
  def initialize(n) = @n = n
  def to_proc
    puts "conv to_proc #{@n}"
    n = @n
    proc { |x| [n, x] }
  end
end
def ap(&b) = b ? b.call(1) : :noblk
[false, true].each do |flag|
  p(flag && ap(&[9]))
  p(flag ? ap(&[8]) : :skip)
  r = ap(&[7]) if flag
  p r
  p(flag && ap(&3))
  x = flag || ap(&[6])
  p x
  p(flag && ap(&Conv.new(5)))
  c = Conv.new(4)
  y = flag || ap(&c)
  p y
end
def use(r) = r&.map(&[9])
p use(nil)
p use([1, 2])
$n = 0
def pick(v)
  $n += 1
  v
end
p pick(nil)&.map(&Conv.new(3))
p pick([3])&.map(&Conv.new(2))
p $n
