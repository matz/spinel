# define_method given a Proc made under another self (a class method's
# lambda, a constant, a local, `&` of a call's result): the method runs the
# Proc on its receiver, with its arguments and block, as a lambda.
class Maker
  def initialize(n) = @n = n
  def n = @n
  def self.scaled(k) = lambda { |x| n * k + x }
  def self.selfish(k) = lambda { |x| self.n * k + x }
  def self.pair = proc { |x, y| [self.class, x, y] }
  def self.early = proc { |x| return x * 2 if x > 0; -1 }
  def self.rest = proc { |a, *r| [a, r] }
  def self.opts = proc { |x, y = 2, *r, k: 1| [n, x, y, r, k] }
  def self.kwreq = lambda { |a, b:| [n, a, b] }
  def self.with_block = proc { |x, &b| b.call(n + x) }
end

KW = Maker.kwreq

class Made < Maker
  define_method(:scaled, Maker.scaled(100))
  define_method(:selfish, Maker.selfish(10))
  local = Maker.scaled(20)
  define_method(:from_local, local)
  define_method(:from_amp, &Maker.scaled(30))
  define_method(:from_const, &KW)
  define_method(:pair, Maker.pair)
  define_method(:early, Maker.early)
  define_method(:rest, Maker.rest)
  define_method(:opts, Maker.opts)
  define_method(:with_block, Maker.with_block)
  private define_method(:hidden, Maker.scaled(1))
  def show(x) = hidden(x)
  [:a, :b].each { |m| define_method(m, Maker.scaled(m == :a ? 2 : 3)) }
  if true
    define_method(:branch, Maker.scaled(4))
  end
  define_singleton_method(:on_class, Maker.selfish(5))
  def self.n = 7
end

m = Made.new(2)
p m.scaled(5), m.selfish(5), m.from_local(1), m.from_amp(1)
p m.from_const(1, b: 2)
p m.pair(1, 2)
[[], [1], [1, 2, 3], [[1, 2]]].each do |a|
  begin
    p m.pair(*a)
  rescue ArgumentError => e
    puts "ArgumentError: #{e.message}"
  end
end
begin
  m.from_const(1)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
p m.early(3), m.early(-3)
p m.rest(1), m.rest(1, 2, 3), m.rest([4, 5])
p m.opts(1), m.opts(1, 3, 4, k: 9)
p m.with_block(1) { |v| v * 10 }
p m.show(1), m.a(1), m.b(1), m.branch(1)
begin
  m.hidden(1)
rescue NoMethodError => e
  puts e.message
end
p Made.on_class(1)

p Made.instance_method(:pair).arity, Made.instance_method(:rest).arity, Made.instance_method(:opts).arity
p Made.instance_method(:pair).parameters
p Made.instance_method(:opts).parameters
p Made.instance_method(:from_const).arity, Made.instance_method(:from_const).parameters
held = m.method(:opts)
p held.arity, held.parameters, held.call(7)
p Made.instance_method(:scaled).bind(Made.new(6)).call(8)
p Made.instance_methods(false).sort.first(4)

class Other
  def n = 1000
end
p Other.new.instance_exec(1, &Maker.scaled(1))
