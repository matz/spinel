class C; def a = 1; end
c = C.new
p (c.a rescue "err")
class C; private :a; end
p (c.a rescue "err")
