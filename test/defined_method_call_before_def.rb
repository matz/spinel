class A; end
o = A.new
p defined?(o.v)
class A; def v = 1; end
p defined?(o.v)
p defined?(A.new.w)
class A; def w = 1; end
p defined?(A.new.w)
