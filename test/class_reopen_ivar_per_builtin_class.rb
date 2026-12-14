# A class-level @ivar of a method added to Class (or to Module) belongs to
# the class the method runs on: each builtin class and module has its own,
# as each class of the program has.
module Registry
  def register(x)
    (@reg ||= []) << x
    @reg.size
  end
  def registered = @reg
end
class Class
  include Registry
  def tag=(v)
    @tag = v
  end
  def tag = @tag
  def bump
    @n = (@n || 0) + 1
  end
  def note(v)
    @notes ||= []
    @notes << v
    [1, 2].each { |x| @sum = (@sum || 0) + x }
    @notes
  end
  def sum = @sum
  def noted? = defined?(@notes) ? true : false
  attr_accessor :label
  def memo
    @memo ||= { name => 1 }
  end
  def acc(v)
    f = ->(x) { @acc = (@acc || 0) + x }
    f.call(v)
    g = proc { @acc }
    $g = g
    g.call
  end
end
class Module
  def mark(v)
    @marks = (@marks || 0) + v
  end
end
class Foo; end
class Bar < Foo; end
class MyStr < String; end
module M; end

String.tag = 1
Array.tag = 2
Foo.tag = 3
p String.tag, Array.tag, Hash.tag, Foo.tag, Bar.tag, Integer.tag
p String.bump, String.bump, Array.bump, Foo.bump, Foo.bump, Bar.bump
ks = [String, Array, Foo, Symbol]
ks.each { |k| k.tag = k.name.size }
p ks.map(&:tag), String.tag, Symbol.tag, Hash.tag

# an Array, a Hash and a String held per class, a block's and a proc's reads
p String.noted?, Array.noted?
p String.note("a"), Array.note("b"), String.note("c"), Foo.note("f")
p String.sum, Array.sum, Hash.sum, Foo.sum
p String.noted?, Array.noted?, Hash.noted?
String.label = "s"
Integer.label = "i"
p String.label, Integer.label, Float.label, Foo.label
p String.memo, Symbol.memo, String.memo.equal?(String.memo)
p String.acc(10), Array.acc(20), String.acc(1), $g.call
GC.start
p String.note("d"), Array.note("e"), Symbol.memo, String.label

# a module included into Class, and a subclass of a builtin
p String.register(:a), Array.register(:b), String.register(:c), MyStr.register(:d), Foo.register(:e)
p String.registered, Array.registered, Hash.registered, MyStr.registered, Foo.registered

# classes the program makes when it runs, and classes known by name
k = Class.new
k2 = Class.new
p k.bump, k.bump, k2.bump, String.bump
p [Errno::ENOENT, Errno::EPIPE, Errno::ENOENT].map { |e| e.bump }
p [Errno::ENOENT, Errno::EPIPE].map { |e| e.memo }

# Module's methods run on modules and classes alike
p Comparable.mark(1), Kernel.mark(2), Comparable.mark(3), String.mark(10), Foo.mark(5), M.mark(7), String.mark(1), M.mark(1)
p [ZeroDivisionError, Errno::ENOENT, StandardError, Process, Math, File, IO, NilClass].map { |c| c.mark(1) }
p ZeroDivisionError.mark(1), StandardError.mark(1), IO.mark(5)

# the reflective reads and writes see the same variable
p String.instance_variable_get(:@acc), Array.instance_variable_get(:@acc), Hash.instance_variable_get(:@acc)
String.instance_variable_set(:@acc, 100)
p String.acc(0), Array.acc(0)
p String.instance_variable_defined?(:@acc), Hash.instance_variable_defined?(:@acc)
