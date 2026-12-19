# A subclass supplies the iterator but still inherits the outer method's
# lookup. A subclass with its own reduce keeps that implementation.
class Base
  include Enumerable
end

class Child < Base
  def each
    yield 7
  end
end

class Own < Child
  def reduce(a, b)
    29
  end
end

def run(x)
  x.reduce(1, :+)
rescue NoMethodError => e
  [e.name, e.receiver.equal?(x)]
end

a, b, d = Base.new, Child.new, Own.new
p run(a), run(b), run(d)
class Base
  undef reduce
end
p run(a), run(b), run(d)
