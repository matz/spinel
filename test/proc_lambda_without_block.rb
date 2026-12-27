# proc, lambda and Proc.new given no block raise ArgumentError where they run.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue ArgumentError => e
  puts "#{n}: #{e.message}"
end
t(1) { proc(&nil) }
t(2) { proc }
t(3) { lambda(&nil) }
t(4) { lambda }
t(5) { Proc.new }
t(6) { Proc.new(&nil) }
t(7) { Kernel.proc }
t(8) { Kernel.lambda }
t(9) { x = proc(&nil); x.call }
def mk(&b) = proc(&b)
t(10) { mk }
t(11) { mk { 3 }.call }
class Q; attr_reader :proc; def initialize = @proc = 3; def go = proc; end
p Q.new.go
S = Struct.new(:lambda) { def z = lambda }
p S.new(2).z
