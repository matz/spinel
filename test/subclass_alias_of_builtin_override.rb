# an alias of a builtin's method in a subclass overrides the superclass's method in its own calls
class Coder
  def inspect2 = "i"
  def tag(o) = o.to_s
  def text = "coder"
  def put(k, v) = [k, v]
  def run(s) = "run #{s}"
  def go(x) = [tag(x), text, put(:@z, 1)]
  def call_run = run(3) { |x| x }
end
class A < Coder
  alias tag kind_of?
  alias text class
  alias_method :put, :instance_variable_set
  attr_reader :z
end
class B < A
  def text = super.to_s + "!"
end
class C < Coder
  private
  alias tag instance_of?
  alias_method :run, :Array
end
class D < Coder
  alias run loop
  alias text object_id
end
p Coder.new.go(Coder), A.new.go(Coder), B.new.go(A), C.new.go(Coder)
a = A.new
a.put(:@z, 5)
p a.z, a.tag(A), a.text
p C.new.call_run, C.new.tag(C)
n = 0
p(begin; C.new.run(:x); rescue NoMethodError => e; e.message; end)
p A.instance_methods(false).sort, C.private_instance_methods(false).sort
p A.instance_method(:put).arity, A.new.method(:tag).arity, D.new.text.is_a?(Integer)
class E2 < Coder
  alias run Integer
  def two = run("12") + 1
end
p E2.new.two, E2.new.call_run
begin; E2.new.instance_eval { run("zz") }; rescue ArgumentError => e; puts e.message; end
begin; A.new.tag; rescue ArgumentError => e; puts e.message; end

class Fmt
  def line(s, *r) = s.size
  def out(s) = s.size
  def show(x) = line(x)
  def tell(x) = out(x)
end
class Fmt2 < Fmt
  alias_method :line, :sprintf
  alias_method :out, :print
  def z = line("t%d", 3)
  public :line
end
class Fmt3 < Fmt2
  def out(s) = "three"
end
[Fmt, Fmt2, Fmt3].each { |k| p k.new.show("title"), k.new.tell("title") }
p Fmt2.new.z, Fmt2.new.line("a%d", 1)
class Loader
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Loader2 < Loader; alias_method :load, :require; end
begin; p Loader2.new.load_file("no_such_title".to_s); rescue LoadError => e; puts e.message; end
