# A receiverless call in an instance_eval / instance_exec block on an
# exception names the exception's method, as CRuby's does

class Foo
  attr_reader :name
  def initialize(n) = @name = n
end
p Foo.new("f").name
e = NameError.new("boom", :zz)
p e.instance_exec(2) { |n| [message * n, name] }
p e.instance_eval { |x| x.equal?(self) }
p e.instance_eval { self.class }
p e.instance_eval { @nothing }
p e.instance_eval { backtrace }
p e.instance_eval { full_message rescue 1 }.class
k = KeyError.new("k", receiver: {a: 1}, key: :b)
p k.instance_eval { [key, receiver] }
s = StopIteration.new("s")
p s.instance_eval { result }
begin
  [].fetch(3)
rescue IndexError => err
  p err.instance_eval { message }
end
x = [NameError.new("boom", :zz), Foo.new("x")][ARGV.size]
p x.instance_eval { name }
# a program subclass's ivars are the exception's own in the block
class IvE < StandardError
  def initialize(m) = (@extra = 7; super(m))
end
begin
  raise IvE, "iv"
rescue => ex
  p ex.instance_eval { @extra }
  ex.instance_eval { @extra = 8; @more = :m }
  p ex.instance_variable_get(:@extra)
  p ex.instance_eval { [@extra, @more, @none] }
end
# a boxed receiver's own method binds ahead of main's top-level def
def detail_of = "main's"
def message = "main's"
y = [RuntimeError.new("r"), KeyError.new("k"), 5][ARGV.size]
p y.instance_eval { message }
z = [5, RuntimeError.new("r")][ARGV.size]
p z.instance_eval { message }
# and a program class's own method does too
class OwnMm; def mm = "own"; end
def mm = "main's"
o = [OwnMm.new, 5][ARGV.size]
p o.instance_eval { mm }
# a top-level def placed after the call: the boxed receiver's own method
# answers, written bare, as send or with self; a name only main's def has
# is the def once it runs, and the receiver's NameError before
w = [RuntimeError.new("w"), KeyError.new("v")][ARGV.size]
p w.instance_eval { detailed_message }
p w.instance_eval { self.detailed_message }
p w.instance_eval { send(:detailed_message) }
begin
  w.instance_eval { later_def }
rescue NameError => er
  p [er.class, er.message]
end
begin
  w.instance_eval { self.later_def }
rescue NameError => er
  p [er.class, er.message]
end
def detailed_message = "main's"
def later_def = "later"
p w.instance_eval { later_def }
p w.instance_eval { self.later_def }
p w.instance_eval { send(:later_def) }
