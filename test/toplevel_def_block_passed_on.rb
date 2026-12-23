# A method passes the block it was given to a top-level def, or to a method of
# Object's, that a subclass overrides. The method is called on the class
# itself, on the subclass, on one below it, and on a sibling with no override.
def tick(&b)
  yield 1
  yield 2
  :root
end
class A
  def go(&b)
    tick(&b)
  end

  def own(&) = self.tick(&)
end
class B < A
  def tick
    yield 5
    :b
  end
end
class C < A; end
class D < B; end
b = B.new
p b.go { |x| p x }, A.new.go { |x| p x }
[A, B, C, D].each { |k| p k.new.own { |x| p [k, x] } }
p C.new.go { |x| p x }, D.new.go { |x| p x }
p C.new.own { |x| p x }

# the overrides answer an Integer or nil, and take arguments
def scan(a = 1, *r, k: 0)
  yield a + k
  5
end
class Reads
  def all(&b)
    r = scan(2, 9, k: 1, &b)
    r
  end
end
class Skips < Reads
  def scan(a = 1, *r, k: 0)
    yield [a, r, k]
    nil
  end
end
class Plain < Reads; end
x = Skips.new.all { |v| p v }
p x, x.nil?
p Plain.new.all { |v| p v }, Reads.new.all { |v| p v }
p Plain.new.all { |v| break v * 2 }, Skips.new.all { |v| break v }

class Object
  def visit
    yield :object
    1.5
  end
end
class Tour
  def run(&b) = visit(&b)
end
class Trek < Tour
  def visit
    yield :trek
    "s"
  end
end
class Walk < Tour; end
p Tour.new.run { |v| p v }, Trek.new.run { |v| p v }, Walk.new.run { |v| p v }
