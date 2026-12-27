# A literal block is kept where a method of the call's name may use it: by a
# yield, a block parameter, block_given?, a forward, an alias, a super out of
# a define_method, or a class's initialize.
class A
  def f = 1
  def g = yield
  def h(&b) = b ? b.call : :none
  def i = block_given? ? :y : :n
  def j(*a) = g { a }
  alias k g
  alias l f
  def m(...) = h(...)
  define_method(:n) { |&b| b&.call }
  define_method(:o) { 5 }
end
a = A.new
p a.f { 9 }, a.g { 9 }, a.h { 9 }, a.i { }, a.j(1) { 2 }, a.k { 9 }, a.l { 9 }, a.m { 9 }, a.n { 9 }, a.o { 9 }
p a.send(:g) { 7 }, a.public_send(:f) { 7 }, a.__send__(:h) { 7 }
class P0; def initialize; @x = yield; end; attr_reader :x; end
class P1 < P0; end
class P2; def initialize = @x = 2; def x = @x; end
class P3 < P2; end
p P1.new { 4 }.x, P3.new { 4 }.x, P1.send(:new) { 6 }.x
S = Struct.new(:a) { def b = a + 1 }
p S.new(1).b, S.new(1) { 3 }.b
p Class.new { def q = 8 }.new.q, Array.new(2) { 3 }, Hash.new { |h, k| k }[4]
p "a\xff".scrub { |x| "?" }
p proc { |&b| b.call }.call { 3 }
p [3, 1].first(1) { 2 }, [3, 1].min { |x, y| y <=> x }, [1, 2].count { |x| x > 1 }
p({a: 1}.fetch(:b) { 4 }, ENV.fetch("NOPE_X") { 5 }, [1].delete(3) { :no })
class Up
  def me = block_given? ? "block" : "none"
end
class Down < Up
  def self.setup
    define_method(:me) { super() }
  end
  setup { 99 }
end
p Down.new.me { 5 }
class Oops < StandardError
  def initialize(m = nil) = super(m || yield)
end
p Oops.exception { "made" }.message
