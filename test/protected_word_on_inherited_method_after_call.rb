# A later or conditional `protected` on an inherited method: a call that
# runs before the word answers, one after it is refused unless the
# caller's self is kind_of the word's class.
class P
  def go = 1
  def from_p(o) = (o.go rescue :err)
end
class C < P
  def peer(o) = (o.go rescue :err)
end
class D
  def d(o) = (o.go rescue :err)
end
def run(o) = (o.go rescue :err)
def any(o) = (o.go rescue :err)
objs = [C.new, P.new, 1]
p run(C.new)
p C.new.peer(C.new)
p objs.map { |o| any(o) }
class C
  protected :go
end
p run(C.new)
p C.new.peer(C.new)
p run(P.new)
p objs.map { |o| any(o) }
p D.new.d(C.new), C.new.from_p(C.new), P.new.from_p(C.new)
class C
  public :go
end
p run(C.new)

class Q
  def go = 2
end
class E < Q
  def peer(o) = o.go
end
def runq(o)
  o.go
rescue NoMethodError => e
  e.message
end
p runq(E.new)
if ARGV.empty?
  class E
    protected :go
  end
end
p runq(E.new)
p E.new.peer(E.new)
