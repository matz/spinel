# `recv.method(:name)` on a parameter that one caller fills with a builtin
# value and another leaves to its default, an object of the program's: the
# Method is of whichever the parameter holds at the run.
class Own
  def call(e) = [:own, e]
  def initialize(n) = @n = n
  def succ = [:succ, @n]
  def floor = [:floor, @n]
  def length = [:length, @n]
  def sum = [:sum, @n]
  def to_s = [:to_s, @n]
  def year = [:year, @n]
  def message = [:message, @n]
  def size = [:size, @n]
  def arity = [:arity, @n]
  def numerator = [:numerator, @n]
  def source = [:source, @n]
  def name = [:name, @n]
  def upcase = [:upcase, @n]
end

def of1(l) = l.method(:succ)
def at1(s = Own.new(1)) = of1(s)
p at1.call
p of1(12).call
p at1.arity

def of2(l) = l.method(:floor)
def at2(s = Own.new(2)) = of2(s)
p at2.call
p of2(1.5).call
p at2.arity

def of3(l) = l.method(:length)
def at3(s = Own.new(3)) = of3(s)
p at3.call
p of3(:ab).call
p at3.arity

def of4(l) = l.method(:sum)
def at4(s = Own.new(4)) = of4(s)
p at4.call
p of4((1..3)).call
p at4.arity

def of5(l) = l.method(:to_s)
def at5(s = Own.new(5)) = of5(s)
p at5.call
p of5(true).call
p at5.arity

def of6(l) = l.method(:year)
def at6(s = Own.new(6)) = of6(s)
p at6.call
p of6(Time.at(0).utc).call
p at6.arity

def of7(l) = l.method(:message)
def at7(s = Own.new(7)) = of7(s)
p at7.call
p of7(RuntimeError.new("x")).call
p at7.arity

def of8(l) = l.method(:size)
def at8(s = Own.new(8)) = of8(s)
p at8.call
p of8("abc").call
p at8.arity

def of9(l) = l.method(:size)
def at9(s = Own.new(9)) = of9(s)
p at9.call
p of9({ a: 1 }).call
p at9.arity

def of10(l) = l.method(:arity)
def at10(s = Own.new(10)) = of10(s)
p at10.call
p of10(proc { |a| a }).call
p at10.arity

def of11(l) = l.method(:numerator)
def at11(s = Own.new(11)) = of11(s)
p at11.call
p of11(3r).call
p at11.arity

def of12(l) = l.method(:source)
def at12(s = Own.new(12)) = of12(s)
p at12.call
p of12(/ab/).call
p at12.arity

def of13(l) = l.method(:name)
def at13(s = Own.new(13)) = of13(s)
p at13.call
p of13(1.method(:succ)).call
p at13.arity

def of14(l) = l.method(:upcase)
def at14(s = Own.new(14)) = of14(s)
p at14.call
p of14("up").call
p at14.arity

# a Proc's own call, and a keyword's default
def call_of(l) = l.method(:call)
def opt(s = Own.new(0)) = call_of(s)
p opt.call(1)
p opt.arity
p call_of(proc { |a, b| [a, b] }).call(1, 2)

def call_kw(l) = l.method(:call)
def kw(s: Own.new(0)) = call_kw(s)
p kw.call(2)
p call_kw(->(a) { a + 1 }).call(4)

# a class method's `new`, called on a subclass
class Base
  class << self
    def attach(s = new) = wrap(s)
    def wrap(l) = (l.respond_to?(:parameters) ? l : l.method(:call)).parameters
  end
  def call(e) = [:base, e]
end
class Sub < Base
end
p Sub.attach
p Base.wrap(proc { |a, b| a })
