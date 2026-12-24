class Foo; def call(a, b); a + b; end; end
objs = [Foo.new, proc { |x, y, z| 1 }]
objs.each { |o| puts o.method(:call).arity }
