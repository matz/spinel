# A StringIO subclass with its own write: puts, print and << hand each
# line or argument to that write, as CRuby's StringIO does.
require "stringio"

class Up < StringIO
  def write(s) = super(s.to_s.upcase)
end

b = Up.new
b.puts "hi"
b << "x"
b.print "y"
p b.string

u = Up.new
u.puts
u.puts 1, nil, [2, [3, "a\n"]], :sym
u.print "x", 2, nil
r = (u << "y" << 3)
p r.equal?(u)
p u.puts("z")
p u.print("w")
u.write("raw")
u.putc "c"
p u.string

# a write of a rest parameter takes a line and its newline in one call
class Two < StringIO
  def write(*a)
    $log << a.size
    super(*a.map { |x| "<#{x}>" })
  end
end
$log = []
t = Two.new
t.puts "a"
t.puts "b\n"
t.print "c", "d"
t << "e"
p t.string, $log

# from a superclass or an included module
class Mid < StringIO
  def write(s) = super("[#{s}]")
end
class Leaf < Mid; end
l = Leaf.new
l.puts "m"
l << "n"
p l.string
module Rev
  def write(s) = super(s.reverse)
end
class Inc < StringIO
  include Rev
end
i = Inc.new
i.puts "abc"
p i.string

# a private write, and an own puts beside it
class Priv < StringIO
  def write(s) = super(s.upcase)
  private :write
end
v = Priv.new
v.puts "e"
v << "f"
p v.string
class Both < StringIO
  def write(s) = super(s.upcase)
  def puts(*a) = super("own", *a)
end
o = Both.new
o.puts "g"
p o.string

# calls inside the class, on mixed values, and by send
class Up
  def hello
    puts "in"
    self.puts "self"
    print "pr"
    self << "sh"
  end
end
h = Up.new
h.hello
p h.string
objs = [StringIO.new, Up.new]
objs.each { |x| x.puts "poly"; x.print "p"; x << "s" }
objs.each { |x| p x.string }
s = Up.new
s.send(:puts, "x")
s.public_send(:print, "y")
s.method(:<<).call("z")
s.puts(*["q", "r"])
p s.string
plain = StringIO.new
plain.puts "plain"
plain.printf("%05.1f|", 3.14159)
p plain.string

# after remove_method :write, StringIO writes the bytes itself
class Gone < StringIO
  def write(s) = super(s.to_s.upcase)
end
class Gone
  remove_method :write
end
g = Gone.new
g.puts "a"
g << "b"
p g.string

# a temporary receiver stays alive while its write runs
$seen = 0
class Count < StringIO
  def write(s)
    $seen += 1
    super
  end
end
2000.times do |i|
  Count.new.puts
  Count.new.puts "t#{i}"
  Count.new << "u"
end
p $seen
