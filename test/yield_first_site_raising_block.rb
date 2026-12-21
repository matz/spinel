# A method whose yield sits under a rescue of its own is typed once for
# every call site, from the first site's block. A first block whose value
# is a call nothing answers (it raises NoMethodError) typed nothing, and
# the later sites' values were read into that type's slot: a Symbol came
# out nil, a Float or an Array did not compile.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 40]}"; end
class K; def bar; end; end
p t { K.new.foo }, t { :sym }
p t { K.new.foo }, t { 2.5 }
p t { K.new.foo }, t { [1] }
p t { K.new.foo }, t { "x" }
p t { K.new.foo }, t { 1 }
p t { K.new.foo }.class, t { K.new.method(:bar) }.class
p t { :sym }, t { K.new.foo }
