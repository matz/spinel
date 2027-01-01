# The caller's block that super hands on is kept while super's other arguments are made.
# spinel: gc-stress
class Base
  def walk(*a, &b)
    @b = b
    [a, b.call(1)]
  end

  def name(s, *r, &b)
    @b = b
    [s, r.size, b.call(2)]
  end
end

class Sub < Base
  def walk(*a)
    yield 0
    super
  end

  def name(s, *r)
    yield 0
    super(s + "!", *r, "x" + r.size.to_s)
  end
end

s = Sub.new
p s.walk(1, 2) { |x| x + 1 }
p s.walk { |x| [x] }
p s.name("a", 3) { |x| x.to_s }
20.times { |i| s.walk(i, i.to_s) { |x| x + 1 } }
p s.walk(4) { |x| x }
