# respond_to? of a class method, in a block a method of the program's keeps or
# a lazy chain's, answers as of when the block runs, also beside a send whose
# name only the run knows
class C; end
class D; end
class Box
  def each(&b) = (@b = b; self)
  def map = (@b = proc { yield 1 }; self)
  def run = @b.call(1)
end
x = Box.new
x.each { p C.respond_to?(:z) }
y = Box.new.map { p D.respond_to?(:z) }
def C.z = 1
def D.z = 1
x.run
y.run
class E; end
l = [1, 2].lazy.map { |v| p E.respond_to?(:z); v }
def E.z = 1
l.to_a
class F; end
class M
  def method_missing(n, *a, &b) = ($m = b; nil)
  def respond_to_missing?(*) = true
end
M.new.each { p F.respond_to?(:z) }
def F.z = 1
$m.call
p C.send([:respond_to?, :itself][ARGV.size], :w, true)
