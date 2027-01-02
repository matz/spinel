# Keywords alone that a super passes to Kernel's initialize_dup are its one argument, the Hash initialize_copy takes.
class A
  def initialize_copy(o) = p(o)
end
class B < A
  def initialize_dup(o, *a, **kw) = super(*a, **kw)
  def go = initialize_dup(1, tag: 1)
  def go2 = initialize_dup(1, 5)
  def go3 = initialize_dup(1, 5, tag: 1)
end
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
b = B.new
t { b.go }
t { b.go2 }
t { b.go3 }
class A
  def initialize_dup(*a, **kw) = p([a, kw])
end
t { b.go }
t { b.go2 }
t { b.go3 }
