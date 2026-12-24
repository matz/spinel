class A; def length = 3; end
class B; def length = 2.5; end
class C; def length = "three"; end
class D; def length = :sym; end
class E; def length = 1r; end
class F; def length = 2i; end
class G; def length = [1]; end
class H; def length = {k: 1}; end
class Maker
  def via_send = B.new
  def method_missing(n, *a) = n == :ghost ? C.new : super
  def respond_to_missing?(n, p = false) = n == :ghost || super
  define_method(:dm) { D.new }
  def to_str = (E.new.length.to_s)
  def <=>(o) = (F.new; 0)
  include Comparable
  def to_proc = proc { G.new }
  def to_s = (H.new; "m")
end
m = Maker.new
name = ARGV.empty? ? "via_send" : "x"
objs = [A.new, m.send(name), m.dm]
objs << (m <=> m)
sorted = [m, Maker.new].sort
puts "#{m}"
objs << [1].map(&m).first
objs << (Hash.new { |h, k| h[k] = H.new }[:x])
Thread.new { objs << F.new }.join
at_exit { puts "bye" }
objs.each { |o| p(o.respond_to?(:length) ? o.length : o) }
x = objs.first
p x.length
