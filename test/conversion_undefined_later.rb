# An object keeps its to_ary until the undef runs, in every place that asks for it.
class Pair
  def to_ary = [2, 3]
end
class Child < Pair
  undef_method :to_ary
end
class Again
  def to_ary = [6]
end
class Never
  def to_ary = [4]
  undef_method :to_ary
end
def join(x)
  [0] + x
rescue TypeError => e
  e.message
end
def spread(x)
  a, b = x
  [a.is_a?(Pair) ? :self : a, b]
end
def flat(x) = [[x], 1].flatten.map { |e| e.is_a?(Integer) ? e : e.class }
def zipped(x)
  [0].zip(x)
rescue TypeError => e
  e.message
end
x = Pair.new
p join(x), spread(x), flat(x), zipped(x), Array(x), [0, 1, 2, 3] & x
p join(Child.new), flat(Child.new)
p join(Never.new), flat(Never.new)
p join(Again.new)
class Pair
  undef_method :to_ary
end
class Again
  undef_method :to_ary
end
p join(x), spread(x), flat(x), zipped(x), join(Again.new)
class Again
  def to_ary = [5]
end
p join(Again.new), flat(Again.new), join(x), join(Child.new)
