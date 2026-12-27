# respond_to? of a class method a later def makes answers false in a block, as
# the call there raises, also beside a send whose name only the run knows
class C; end
a = [1]
a.each do
  p(C.respond_to?(:z) ? C.z : :none)
  p C.respond_to?(:z)
  begin
    p C.z
  rescue NoMethodError => e
    puts e.class
  end
  p defined?(C.z)
end
def C.z = 1
a.each { p(C.respond_to?(:z) ? C.z : :none) }

module M; end
[3].map do |v|
  if M.respond_to?(:z)
    puts M.z(v)
  else
    puts "absent"
  end
end
module M
  def self.z(v) = v + 1
end
[3].map { |v| puts M.respond_to?(:z) ? M.z(v) : 0 }

class K; end
def keep(&b) = $b = b
keep { p(K.respond_to?(:z) ? K.z : :none) }
$b.call
def K.z = 2
$b.call

# a block a method of the program's keeps, or a lazy chain's, asks when it runs,
# after the def
class C2; end
class D2; end
class Box
  def each(&b) = (@b = b; self)
  def map = (@b = proc { yield 1 }; self)
  def run = @b.call(1)
end
x = Box.new
x.each { p C2.respond_to?(:z) }
y = Box.new.map { p D2.respond_to?(:z) }
def C2.z = 1
def D2.z = 1
x.run
y.run
class E; end
l = [1, 2].lazy.map { |v| p E.respond_to?(:z); v }
def E.z = 1
l.to_a
class F; end
class Missing
  def method_missing(n, *a, &b) = ($m = b; nil)
  def respond_to_missing?(*) = true
end
Missing.new.each { p F.respond_to?(:z) }
def F.z = 1
$m.call

p C.send([:respond_to?, :itself][ARGV.size], :w, true)
p C.send(ARGV[0] || :respond_to?, :z, true)
