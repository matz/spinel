# A class method that takes a rest and keywords, called on a Class value
# (a parameter, a local first written under a condition, a block's
# parameter): each class the value may hold gets an arm of the call's
# switch, which binds the rest and the keywords as a direct call does.
module A
  def self.foo(*a, k: 0, **o) = [:a, a, k, o]
end
module C
  def self.foo(x, *a, k:) = [:c, x, a, k]
end
class K
  def self.foo(*a, **kw) = [:k, a, kw]
end
def go(m, *args, **kw) = m.foo(*args, **kw)
p go(A, 1, 2, k: 3, z: 4)
p go(C, 1, 2, k: 3)
p go(K)
p go(K, 1, j: 2)
begin
  go(C, 1)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
begin
  go(C, 1, k: 1, z: 2)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
h = { k: 5 }
[A, C, K].each { |m| p m.foo(9, **h) }
p [A, K].map { |m| m.foo(1, 2) }
# a `**` operand a later keyword value changes
def gr(m, h) = m.foo(7, **h, z: h.clear)
p gr(A, { x: 1 }), gr(K, { x: 1 })

# a local first written under a condition, and a method_missing that
# forwards whatever it is given (a call it takes as the hook's)
class Ctx
  def on! = :on
end
module R
  module B
    class << self
      def context = @c ||= Ctx.new
      def method_missing(name, *args, **kwargs, &block)
        if context.respond_to?(name)
          context.send(name, *args, **kwargs, &block)
        else
          super
        end
      end
      def respond_to_missing?(n, p = false) = context.respond_to?(n, p) || super
    end
  end
end
if ARGV.empty?
  b = K
  p b.foo(1, k: 2)
end
p R::B.on! if ARGV.empty?
