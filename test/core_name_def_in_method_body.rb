# A def of a name the core answers (a private Kernel function's, one of Object's methods), made by a method's body:
# a call before that body runs is the core's, and one after it the program's.
# Kernel functions, called bare and with a receiver
class Fns
  def self.setup = Fns.class_eval { def open(*a) = [:mine, a]; def select(*a) = [:sel, a.size]; def gets = :g; def system(*a) = :sys }
  def a = open("/dev/null") { |f| f.read }
  def b = open("/dev/null").class
  def c = select([], [], [], 0)
  def d = open("/nonexist/fns")
  def e = open
  def f = system("exit 3")
  def g = [select(1, 2, 3, 4, 5), 1]
end
def said = (yield rescue "#{$!.class}: #{$!.message}")
fns = Fns.new
p fns.a, fns.b, fns.c, said { fns.d }, said { fns.e }, fns.f, $?.exitstatus, said { fns.g }
Fns.setup
p fns.a, fns.b, fns.c, fns.d, fns.e, fns.f, fns.g

# counts the core method does not take
class Counts
  def self.setup
    Counts.class_eval do
      def dup(deep) = deep
      def is_a? = :none
      def hash(a, b = 2) = [a, b]
      def frozen?(*) = :f
    end
  end
end
cnt = Counts.new
def told = (yield rescue puts("#{$!.class}: #{$!.message}"))
p Counts.instance_methods(false)
told { cnt.dup(1) }
told { cnt.is_a? }
told { cnt.hash(1) }
told { cnt.frozen?(1) }
p told { cnt.frozen? }
p told { cnt.is_a?(Counts) }
Counts.setup
p Counts.instance_methods(false).sort
p cnt.dup(1), cnt.is_a?, cnt.hash(1), cnt.frozen?(1), cnt.frozen?
told { cnt.dup }
told { cnt.is_a?(Counts) }

# super into the Kernel function
class SupPuts
  def self.setup = SupPuts.class_eval { def puts(*a) = super("[", *a) }
  def go = puts("sp", "y")
end
sp = SupPuts.new
sp.go
SupPuts.setup
sp.go

# super into format
class SupFormat
  def self.setup = SupFormat.class_eval { def format(f, *a) = super("<#{f}>", *a) }
  def go = format("%d-%d", 1, 2)
end
sf = SupFormat.new
p sf.go
SupFormat.setup
p sf.go

# a superclass's def behind
class Upper
  def format(*a) = "base:#{a.size}"
end
class Under < Upper
  def self.setup = Under.class_eval { def format(*a) = "app:" + super }
  def go = format("%d", 1)
end
un = Under.new
p un.go, un.format(1)
Under.setup
p un.go, un.format(1), Upper.new.format

# method_missing
class Missing
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(n, p = false) = n == :open || super
  def self.setup = Missing.class_eval { def open(*a) = [:open, a]; def zork = 1 }
end
ms = Missing.new
p ms.open(1), ms.zork, ms.respond_to?(:open), ms.format("a")
Missing.setup
p ms.open(1), ms.zork, ms.respond_to?(:open), ms.format("a")

# to_s and inspect
class Text
  def initialize = @a = 1
  def self.setup
    Text.class_eval do
      def to_s = "mine"
      def inspect = "<mine>"
    end
  end
end
tx = Text.new
p Text.instance_methods(false)
p tx.to_s.start_with?("#<Text:0x"), "#{tx}".start_with?("#<Text"), tx.inspect.end_with?(" @a=1>")
p [tx].inspect.include?("@a=1")
Text.setup
p Text.instance_methods(false).sort
p tx.to_s, "#{tx}", tx.inspect, [tx]
puts tx
p tx

# exit, abort, sleep and system
class Proc1
  def self.setup = Proc1.class_eval { def system(*a) = [:s, a]; def sleep(n) = [:z, n]; def srand(*) = 0; def exit(*a) = :no; def abort(*a) = :noab }
  def a = system("true")
  def b = sleep(0)
  def c = (exit(3) rescue 1)
  def d = begin; abort; rescue SystemExit => e; e.status; end
  def e = begin; exit(4); rescue SystemExit => e; e.status; end
end
pr = Proc1.new
p pr.a, pr.b, pr.d, pr.e
Proc1.setup
p pr.a, pr.b, pr.d, pr.e, pr.c

# a module's method
module Kit
  def self.install = Kit.class_eval { def then(*) = :t; def format(*a) = [:f, a]; def dup = :d }
end
class KitA
  include Kit
  def go = format("%02d", 3)
end
class KitB
  include Kit
  def format(*a) = super
end
kit = KitA.new
p kit.go, kit.then { 1 }, kit.dup.class, kit.respond_to?(:format)
begin; kit.format(1); rescue NoMethodError => e; puts e.message; end
Kit.install
p kit.go, kit.then { 1 }, kit.dup, kit.respond_to?(:format), kit.format(1), KitB.new.format(2)
p Kit.instance_methods.sort, KitA.instance_methods(false)

