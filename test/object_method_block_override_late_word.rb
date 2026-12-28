# A call with a block that reaches Object's method runs a subclass's own
# method, also where a later undef or remove_method takes the name away.
class Object
  def tick(&b)
    b ? yield(1) : p(:none)
    :root
  end

  def mark
    yield 1
    :root
  end

  def walk(&b)
    b.call(1)
    3
  end

  def step(a = 1)
    yield a if block_given?
    3
  end
end

class A
  def pass(&b) = tick(&b)
  def bare = tick { |x| p x }
  def on_self = self.tick { |x| p x }
  def drop = mark { |x| p x }

  def total
    t = 0
    r = walk { |x| t += x }
    [r, t]
  end

  def steps
    s = []
    r = step(1) { |x| s << x }
    [s, r]
  end
end

class B < A
  def tick(&b)
    yield 2 if b
    :b
  end

  def mark
    yield 3
    :b
  end

  def walk(&b)
    x = super
    x
  end

  def step(a = [super(), 1])
    yield a if block_given?
    9
  end
end

class C < A
  def tick(&b) = p(:c)
end

class D < C; end

class E < B
  def mark
    yield 4
    :e
  end

  def walk(&b)
    super
    7
  end
end

def show(o)
  p o.pass { |x| p x }
  p o.bare
  p o.on_self
rescue NameError => e
  p e.class
end

[A, B, C, D, E].each { |k| show(k.new) }
[A, B, E].each { |k| p k.new.drop, k.new.total, k.new.steps }

class C
  undef tick
end

class E
  remove_method :mark
end

[A, B, C, D, E].each { |k| show(k.new) }
