class A; def foo = "A"; end
class B; def foo = "B"; end
# shape: h = {a: A.new}; puts h.fetch(:a, B.new).foo; puts h.fetch(:z, B.new).foo
h = {a: A.new}; puts h.fetch(:a, B.new).foo; puts h.fetch(:z, B.new).foo
