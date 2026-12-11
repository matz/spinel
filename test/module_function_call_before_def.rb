# A class-side call that runs before a module's module_function def (named,
# worded or a section) finds no method there: a name only the program
# defines raises NoMethodError, an include of the module into Object after
# the def changes nothing, and a name the core answers privately (a Kernel
# function, for a class's own `def self.` too) raises NoMethodError for a
# private method, which respond_to? does not report, or calls the module's
# method_missing where it has one by then. After the def the copy answers.
def t
  r = yield
  r.inspect
rescue NoMethodError => e
  "#{e.class}: #{e.message}"
end
module A; end
module B; end
module P; end
class C; end
class D < C; end
module MM
  def self.method_missing(n, *a) = [:mm, n, a]
end
module LM; end
puts t { A.foo2(4) }
puts t { B.foo3(5) }
puts t { P.puts(4) }
puts t { P.sleep }
puts t { C.format("%d", 3) }
puts t { D.format("%d", 3) }
puts t { (P.puts(1) rescue 7) + 1 }
puts t { P.respond_to?(:puts) }
puts t { MM.puts(1) }
puts t { [1].map { MM.puts(2) } }
w = [MM, 1].first
puts t { w.puts(3) }
puts t { LM.puts(4) }
def go = [B.puts(1), B.foo3(2)]
puts t { go }
module A
  module_function
  def foo2(*a) = [:a, a]
end
module B
  def foo3(*a) = [:b, a]
  module_function :foo3
  def self.puts(*a) = [:bp, a]
end
module LM
  def self.method_missing(n, *a) = [:lm, n, a]
end
module MM; module_function def puts(*a) = [:mf, a]; end
module LM; module_function def puts(*a) = [:lf, a]; end
puts t { MM.puts(5) }
puts t { LM.puts(6) }
module P
  def puts(*a) = [:p, a]
  module_function :puts
  module_function def sleep(*a) = [:s, a]
end
class C
  def self.format(*a) = [:cf, a]
end
puts t { A.foo2(4) }
puts t { B.foo3(5) }
puts t { P.puts(4) }
puts t { P.sleep }
puts t { C.format("%d", 3) }
puts t { D.format("%d", 3) }
puts t { go }
v = [A, 1].first
puts t { v.foo2(6) }
include A
include P
$stdout.puts t { foo2(7) }
$stdout.puts t { sleep(8) }
