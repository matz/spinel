# =~ on an object that may be nil, whose class has no =~
def v(x) = x
class C; end
v(C.new)
class D; end
def w(x) = x
w(D.new)
def arg
  puts "arg"
  1
end
def t
  yield
rescue NoMethodError => e
  [e.message, e.args, e.name]
end
p t { v(nil) =~ 1 }
p t { v(C.new) =~ 1 }
p t { v(nil) =~ arg }
p t { v(C.new) =~ arg }
x = v(nil) =~ /a/
p x.inspect, (v(nil) =~ "a").nil?
p t { w(nil) =~ v(nil) }
a = [v(nil), v(C.new)]
p t { a[0] =~ /a/ }
class E
  def =~(o) = [:e, o]
end
def u(x) = x
u(E.new)
p u(E.new) =~ 2
class F; end
class G < F; def =~(o) = :g; end
def y(x) = x
y(F.new)
p t { y(nil) =~ 1 }, y(G.new) =~ 1
