# The `&expr` of a call runs, in its turn, where the method called takes no
# block: it was left out of the call where nothing ahead of it had an effect.

def none(t) = (puts("none #{t}"); nil)
def made(t) = (puts("made #{t}"); proc { t })
def bad = (puts("bad"); 5)

def plain = "plain"
def named(&b) = b ? b.call : "no block"

class Q
  def plain = "Q's"
  def with(x) = x
  def yields = block_given? ? yield : "no block"
  def self.build = new
  def self.made_by = build(&none(1))
  def on_self = plain(&none(2))
  def on_explicit_self = self.plain(&made(3))
  def with_argument = with(4, &none(4))
  def by_literal_name = send(:plain, &none(5))
  def statement
    plain(&none(6))
    7
  end
  def computed(name) = send(name, &none(8))
  def computed_proc(name) = send(name, &made(9))
  def computed_public(name) = public_send(name, &none(10))
end

class R < Q
  def plain = super(&none(11))
end

q = Q.made_by
p q.on_self, q.on_explicit_self, q.with_argument, q.by_literal_name, q.statement
first = ARGV.empty? ? :plain : :yields
second = ARGV.empty? ? :yields : :plain
p q.computed(first), q.computed(second)
p q.computed_proc(first), q.computed_proc(second)
p q.computed_public(first)
p R.new.plain

# a name the run gives picks Kernel's binding, which has no compiled form:
# the operand runs ahead of its raise
begin
  q.computed(ARGV.empty? ? :binding : :plain)
rescue NotImplementedError
end

p plain(&none(12)), plain(&(puts "in parentheses"; nil))
p defined?(plain(&none(13)))
p named(&none(15)), named(&made(16)), [1, 2].map(&made(17))

# the value is still converted
begin
  plain(&bad)
rescue TypeError => e
  puts e.message
end

# not run where a safe navigation skips the call
none_at_all = ARGV.empty? ? nil : q
p none_at_all&.plain(&none(18))

# a builtin called with a `&` keeps the form it is known by
class T
  def self.hook = nil
  attr_accessor(:a, &hook)
  private(:a=, &hook)
  def initialize = self.a = 3
end
puts("kept", &T.hook)
p T.new.a

# and keeps it where another class has a method of the builtin's name
class Shadow
  def puts(*) = "Shadow's puts"
  def attr_accessor(*) = "Shadow's attr_accessor"
  def attr_reader(*) = nil
  def new(*) = nil
  def shown = puts("a", &U.said(19))
end
class U
  def self.said(t) = (puts("said #{t}"); nil)
  def self.hook = nil
  attr_accessor(:a, &hook)
  attr_reader(:b, &hook)
  def initialize = @b = self.a = 4
end
puts("still kept", &T.hook)
Pair = Struct.new(:l, :r, &T.hook)
p U.new.b, Pair.new(1, 2).r
p Shadow.new.shown, Shadow.new.attr_accessor(:a, &U.said(20))

# a method called by an alias, and by an alias of that
alias other plain
class Q
  alias_method :aliased, :with
  alias again aliased
  def on_alias = aliased(5, &none(21))
end
p other(&none(22)), q.on_alias, q.again(6, &made(23)), q.send(:again, 7, &none(24))
