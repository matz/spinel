# --emit-rbs leaves out a method whose name RBS cannot write, bare or quoted
# (a backquote in it, or a space or a colon leading it), and writes a name
# with a line break quoted.
class Q
  define_method(:"é`x") { 1 }
  define_method(:" sp") { 2 }
  define_method(:":c") { 3 }
  define_method(:"a\nb") { 4 }
  def count = 5
end
q = Q.new
p q.send(:"é`x"), q.send(:" sp"), q.send(:":c"), q.send(:"a\nb"), q.count
