# A class macro that wraps an operator of its class.
class Money
  attr_reader :v
  def initialize(v) = @v = v
  def self.checked(n)
    plain = instance_method(n)
    define_method(n) do |o|
      raise TypeError, "#{n} of a #{o.class}" unless o.is_a?(Money)
      plain.bind(self).call(o)
    end
  end
  def +(o) = Money.new(@v + o.v)
  def ==(o) = @v == o.v
  def <(o) = @v < o.v
  checked :+
  checked :==
  checked "<"
end
a, b = Money.new(1), Money.new(2)
p (a + b).v, a == b, a == Money.new(1), a < b
begin
  a + 1
rescue TypeError => e
  puts e.message
end

# several at once
class Loud
  def self.trace(*names)
    names.each do |n|
      old = instance_method(n)
      define_method(n) { |*args| puts "call #{n}"; old.bind_call(self, *args) }
    end
  end
  def initialize = @a = [1, 2]
  def [](i) = @a[i]
  def []=(i, v)
    @a[i] = v
  end
  def <<(v)
    @a << v
    self
  end
  def -@ = 7
  def ! = false
  def <=>(o) = 0
  def =~(o) = 3
  trace :[], :[]=, :<<, :-@, :!, :<=>, :=~
end
x = Loud.new
p x[1]
x[0] = 5
x << 9
p x[0], x[2], -x, !x, x <=> x, x =~ x

# Object's own
class Plain
  def self.trace(n)
    old = instance_method(n)
    define_method(n) { |*args| puts "call #{n}"; old.bind_call(self, *args) }
  end
  trace :==
end
y = Plain.new
p y == y, y == 1

# the backtick
class Shell
  def self.logged(n)
    plain = instance_method(n)
    define_method(n) { |s| "[#{plain.bind_call(self, s)}]" }
  end
  def `(s) = s.upcase
  logged :`
  def run = `ls`
end
p Shell.new.run
