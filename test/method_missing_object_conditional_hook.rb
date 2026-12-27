# An Object#method_missing defined under a run-time condition answers a
# call on another receiver once it has run, and the missed call's
# NoMethodError before: a typed receiver, one held in a method's
# parameter that may be either of two classes, a boxed and a maybe-nil
# receiver, a send, and a hook a method defines with class_eval.

class A; end
class B; end

def t
  p yield
rescue NoMethodError => e
  p [:nme, e.name, e.receiver.class]
end

def go(o) = o.zz(5)

t { A.new.zz(1) }
t { go(A.new) }
t { go(B.new) }

if ARGV.size >= 0
  class Object
    def method_missing(n, *a) = [:obj, n, a]
  end
end

t { A.new.zz(1) }
t { go(A.new) }
t { go(B.new) }
x = ARGV.size > 5 ? 1 : A.new
t { x.zz(2) }
y = ARGV.size > 5 ? nil : B.new
t { y&.zz(3) }
t { A.new.send(:zz, 4) }

class C; end
class D; end
def setup = Object.class_eval { def method_missing(n, *a) = [:c, n, a.size] }
def run(o) = o.yy(6, 7)
t { run(C.new) }
setup
t { run(C.new) }
t { run(D.new) }
t { C.new.yy }
