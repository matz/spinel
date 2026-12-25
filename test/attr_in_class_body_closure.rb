# An attr_* in a lambda or a proc of a class body that the body keeps and
# calls later: the accessor is there from the call on, and not before or
# without it; the call's value is the names it defines
def id(v) = v
class A
  id(-> { attr_accessor :n }).call
end
p A.new.n

class B
  f = -> { attr_accessor :n }
  r = f.call
  p r, r.frozen?, r.size
  h = -> { attr_writer :w }
  p h.()
end
b = B.new
b.n = 2
b.w = 5
p b.n, b.instance_variable_get(:@w)

class C
  f = proc { attr_accessor :n }
  f.call if ARGV.empty?
end
p C.new.respond_to?(:n)

def run(f) = f.call
class D
  run(proc { attr_accessor :n })
end
p D.new.respond_to?(:n)

class E
  f = -> { attr_accessor :n }
  F = f
end
p E.new.respond_to?(:n)
E::F.call
e = E.new
e.n = 7
p e.n

class G
  set = -> { attr_writer :v }
  def v = @v
  set.call
  set.call
end
g = G.new
g.v = 3
p g.v

class H
  never = -> { attr_reader :z }
end
p H.new.respond_to?(:z)
