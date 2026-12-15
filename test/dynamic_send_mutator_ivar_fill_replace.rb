# The mutators a run-time-name send reaches store what CRuby stores: through
# an ivar a method_missing forwards to, through a boxed parameter by fill and
# replace, with the value in a splat, and replace on a boxed local
class W
  def initialize(a) = @a = a
  def method_missing(n, *args, &b) = @a.__send__(n, *args, &b)
  def respond_to_missing?(*) = true
end
class V
  def initialize(a) = @a = a
  def go(m, *a) = @a.__send__(m, *a)
end
def s(o, m, *a) = o.__send__(m, *a)
def f(o, *a) = o.fill(*a)
def r(o, *a) = o.replace(*a)

k = ARGV.size
p W.new([1, 2]).insert(1, "w")
p W.new([1, 2]).push(:x, 2.5)
p V.new([1, 2]).go(:push, "w")
p V.new([1, 2]).go(:size)
p s([[1, 2, 3], +"abc"][k], :fill, "f")
p s([[1, 2, 3], +"abc"][k], :replace, ["r", :s])
p s([+"abc", [1, 2, 3]][k], :replace, "zz")
p f([[1, 2, 3], +"abc"][k], "f")
p f([[1, 2, 3], +"abc"][k], 9, 1)
p r([[1, 2, 3], +"abc"][k], ["r", :s])
y = [[1, 2, 3], +"abc"][k]
p y.replace(["r", :s])
h = [{a: 1}, [1]][k]
p h.replace({b: 2})
