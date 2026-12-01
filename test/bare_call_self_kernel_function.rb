# `self.` on a Kernel function (Kernel makes them private) runs Kernel's
# method, as the bare call does: CRuby lets a private method be called on
# self. In a module's method each includer answers for itself, so an
# includer's own method of the name answers its instances only.
def t
  p(yield)
rescue StandardError => e
  p [e.class, e.message]
end

module M
  def gp = [(r = self.puts; r), self.class]
  def gf = self.format("%d-%s", 3, :x)
  def gs = self.sprintf("%05.1f", 2.25)
end
class A
  include M
  def puts(*) = :a_puts
  def format(*) = :a_format
end
class B
  include M
end
[A.new, B.new].each do |o|
  t { o.gp }
  t { o.gf }
  t { o.gs }
end

class D
  def gp = [(r = self.puts(1, 2); r), self.class]
  def gr = self.raise(ArgumentError, "boom")
end
t { D.new.gp }
t { D.new.gr }
p self.format("%x", 255)

# rand of an Integer that may be nil draws a Float for nil, as rand() does
class E
  def gn(n) = self.rand(n).class
end
t { E.new.gn(ARGV.empty? ? nil : 1) }
t { E.new.gn(ARGV.empty? ? 1 : nil) }

# a class under BasicObject has Kernel's functions only where it includes Kernel
class F < BasicObject
  include ::Kernel
  def gp = self.puts(:f)
end
t { F.new.gp }
