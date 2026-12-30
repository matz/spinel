# A block that yields, given by a method of a subclass to an iterator the
# program wrote in the builtin class above it.
class Range
  def walk
    yield 41
    yield 7
    self
  end
end
class Array
  def walk
    yield 5
    self
  end
end
class Hash
  def walk
    yield :z, 1
    self
  end
end
class Span < Range
  def mine
    n = 0
    walk { |x| n += x; yield x }
    n
  end
  def on_self = self.walk { |x| yield x, 1 }.class
  def early
    walk { |x| return x if yield(x) }
    :none
  end
end
class Row < Array
  def mine
    n = 0
    walk { |x| n += x; yield x }
    n
  end
end
class Opts < Hash
  def mine
    out = []
    walk { |k, v| out << yield(k, v) }
    out
  end
end
p Span.new(1, 3).mine { |x| p x }
p Span.new(1, 3).on_self { |x, i| p x + i }
p Span.new(1, 3).early { |x| x < 9 }, Span.new(1, 3).early { |x| x > 99 }
p Row.new([1]).mine { |x| p x }
p Opts.new.mine { |k, v| [v, k] }
