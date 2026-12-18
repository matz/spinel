# An interpolation's implied to_s calls the version live where it runs,
# typed, boxed, nullable, inherited, an ivar, a statement list's last
# value, in a block, in a reopening loop, and a version with an optional
# parameter, as the explicit call does.

class A
  def to_s = "A1"
end
class B < A; end
class C < B; end
def show(o) = "<#{o}>"
os = [A.new, B.new, C.new, nil, 3, :s]
puts os.map { |o| show(o) }.join(" ")
class B
  def to_s = "B1"
end
puts os.map { |o| show(o) }.join(" ")
c = C.new
puts "#{c}"
class C
  def to_s = "C1"
end
puts "#{c}", os.map { |o| show(o) }.join(" ")

class Tag
  def to_s = "x"
end
class Holder
  def initialize(t) = @t = t
  def show = "<#@t>"
end
t = Tag.new
blk = -> { "#{1; t}!" }
puts Holder.new(nil).show, Holder.new(t).show, blk.()
class Tag
  def to_s = "y"
end
puts Holder.new(nil).show, Holder.new(t).show, blk.(), "#{(t)}"

class Opt
  def to_s(x = 1) = "v1:#{x}"
end
op = Opt.new
puts "#{op}"
class Opt
  def to_s(x = 2) = "v2:#{x}"
end
puts "#{op}"

class Lp
  def to_s = "a"
end
lp = Lp.new
r = []
3.times do |i|
  r << "#{lp}"
  if i == 0
    class Lp
      def to_s = "b"
    end
  end
end
p r

# an exception whose earlier to_s answers no String displays as its class
class Ex < StandardError
  def to_s = 5
end
class Fx < StandardError; end
ex = [Ex.new, Fx.new("f"), 1][0]
puts "#{ex}".sub(/0x\h+/, "0x")
class Ex
  def to_s = "late"
end
puts "#{ex}"

# a non-String to_s result stays encoding-neutral while an actual String sets the encoding
class EncFallback
  def to_s = 5
end
ef = [EncFallback.new, 1][0]
p "#{ef}#{'a'.b}".encoding.name
class EncFallback
  def to_s = 6
end
p "#{ef}#{'a'.b}".encoding.name
class EncStr
  def initialize(flag) = @flag = flag
  def to_s = @flag ? "s" : nil
end
es_nil = [EncStr.new(false), 1][0]
es_str = [EncStr.new(true), 1][0]
p "#{es_nil}#{'a'.b}".encoding.name, "#{es_str}#{'a'.b}".encoding.name
class EncStr
  def to_s = "late"
end
p "#{es_nil}#{'a'.b}".encoding.name
