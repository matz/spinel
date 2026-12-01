# A Proc held in a local and passed with & to an iterator on a boxed
# receiver, as the last expression of a block given to a yielding method:
# the iterator's value is the block's value

def t
  p yield
end

def u
  yield
end

pr = proc { |l| l.to_s }
a = [[1, 2], 1][0]
t { [[1, 2], 1][0].map(&pr) }
t { a.map(&pr) }
t { a.select(&pr) }
t { a.sum(&proc { |x| x * 2 }) }
t { a.each(&pr) }
r = u { a.map(&pr) }
p r
t { x = 1; a.map(&pr) }
h = [{1 => 2}, 1][0]
t { h.map(&proc { |k, v| k + v }) }

class Bag
  include Enumerable
  def each
    yield 3
    yield 4
  end
end
b = [Bag.new, 1][0]
t { b.map(&pr) }
