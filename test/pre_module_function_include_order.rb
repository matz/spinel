module A; module_function; def f = "A"; end
module B; def f = "B"; end
class C; include B; include A; def g = f; end
class D; include A; include B; def g = f; end
p C.new.g, D.new.g
