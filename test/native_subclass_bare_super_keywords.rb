# A bare super into a native class's method, from a method that takes
# keywords or a block: it passes the method's own parameters on.
require 'stringio'
require 'strscan'

class Rest < StringIO
  def gets(*a, **k) = super&.upcase
end
r = Rest.new("ab\ncd\nef\n")
p r.gets, r.gets(chomp: true), r.gets("f", chomp: true), r.gets, r.gets

class Opt < StringIO
  def gets(sep = $/, chomp: false) = super&.upcase
end
o = Opt.new("ab\ncd\nef\n")
p o.gets, o.gets(chomp: true), o.gets("f"), o.gets

class Only < StringIO
  def readlines(chomp: true) = super
  def gets(**k) = super
end
p Only.new("a\nb\n").readlines, Only.new("a\nb\n").readlines(chomp: false)
p Only.new("a\nb\n").gets(chomp: true), Only.new("a\nb\n").gets

# the parameters' values at the super, not the arguments
class Changed < StringIO
  def gets(sep = $/, chomp: false)
    chomp = true
    super
  end

  def write(x, *r, **k)
    x = "<#{x}>"
    super
  end
end
c = Changed.new(+"ab\ncd\n")
p c.gets, c.gets("d")
c = Changed.new
p c.write("x", "y"), c.write("z"), c.string

class Block < StringIO
  def write(*a, &b)
    b&.call
    super
  end

  def read(n = nil, &b)
    s = super
    b ? b.call(s) : s
  end
end
b = Block.new
p b.write("x"), b.write("y", "z") { puts "block" }, b.string
b.rewind
p b.read(1), b.read { |s| s * 2 }

# the same written out
class Written < StringIO
  def gets(*a, **k) = super(*a, **k)&.upcase
  def readlines(*a, chomp: true) = super(*a, chomp: chomp)
end
w = Written.new("ab\ncd\nef\ngh\nij")
p w.gets, w.gets(chomp: true), w.gets("f", chomp: true), w.gets, w.readlines

class Scan < StringScanner
  def scan(re, &b)
    s = super
    b.call(s) if b
    s
  end
end
s = Scan.new("ab cd")
p s.scan(/\w+/) { |x| puts x }, s.scan(/x/)

# the constructor
class Made < StringIO
  def initialize(*a, **k)
    super
  end
end

class Tagged < StringIO
  attr_reader :tag

  def initialize(s = +"", &b)
    super
    @tag = b ? b.call : :none
  end
end
p Made.new(+"q", "r").read, Made.new.string
begin
  Made.new(+"abc", mode: "r").write("z")
rescue IOError => e
  puts e.message
end
p Tagged.new(+"t").read, Tagged.new.tag

# an empty `**k` is no argument, without a splat as well
class Kept < StringIO
  def initialize(s = +"", **k)
    super
  end

  def write(x, **k) = super
  def gets(sep, **k) = super(sep, **k)
end
k = Kept.new
p k.write("x"), k.write("y", a: 1), k.string
k = Kept.new(+"ab\ncd\n")
p k.gets("b"), k.gets("\n", chomp: true), k.gets("\n", chomp: true)
