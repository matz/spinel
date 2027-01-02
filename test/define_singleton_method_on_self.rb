# spinel: not-cruby -- an object has no method table of its own: the call raises NotImplementedError where CRuby defines the method
# define_singleton_method on the self of an object raises where it runs, in the forms that give the object no method:
# a name another such call of the class defines too (:q), one only the run tells, a body that is no block. :size is given.
class Box
  attr_accessor :size
  def initialize = @size = 5
  def plain = define_singleton_method(:q) { 1 }
  def on_self = self.define_singleton_method(:q) { size }
  def computed(n) = define_singleton_method(n) { n }
  def from_lambda = define_singleton_method(:q, -> { 1 })
  def replace = define_singleton_method(:size) { 9 }
  def by_send = send(:define_singleton_method, :q) { 1 }
  def by_send2 = __send__(:define_singleton_method, :q) { 1 }
  def by_public_send = public_send("define_singleton_method", :q) { 1 }
  def unused
    define_singleton_method(:q) { 1 }
    :after
  end
  def unused_send
    send(:define_singleton_method, :q) { 1 }
    :after
  end
  def in_block
    [1].each { |x| define_singleton_method(:q) { x } }
    :after
  end
  def maybe(go)
    define_singleton_method(:q) { 1 } if go
    :after
  end
end
module Tagged
  def tag = define_singleton_method(:q) { 1 }
end
class Sub < Box
  include Tagged
end
Point = Struct.new(:x) do
  def mark = define_singleton_method(:q) { x }
end
def try
  p yield
rescue NotImplementedError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
box = Box.new
try { box.plain }
try { box.on_self }
try { box.computed(:q) }
try { box.from_lambda }
try { box.replace }
try { box.size }
try { box.by_send }
try { box.by_send2 }
try { box.by_public_send }
try { box.unused }
try { box.unused_send }
try { box.in_block }
try { box.maybe(false) }
try { box.maybe(true) }
try { Sub.new.plain }
try { Sub.new.tag }
try { Point.new(1).mark }
try { box.instance_eval { define_singleton_method(:q) { 1 } } }
try { box.instance_exec(2) { |k| define_singleton_method(:q) { k } } }

# The arguments run ahead of the raise, in order, and `&expr` is converted.
class Args
  def name = (puts "name"; :q)
  def body = (puts "body"; -> { 1 })
  def both = define_singleton_method(name, body)
  def passed = define_singleton_method(name, &body)
  def sent = send(:define_singleton_method, name, &body)
  def splat = define_singleton_method(*[name, body])
  def number = define_singleton_method(:q, &3)
  def parens = (self).define_singleton_method(:q) { 1 }
  def parens_sent = ((self)).send(:define_singleton_method, :q) { 1 }
end
try { Args.new.both }
try { Args.new.passed }
try { Args.new.sent }
try { Args.new.splat }
begin; Args.new.number; rescue TypeError => e; puts e.message; end
try { Args.new.parens }
try { Args.new.parens_sent }
begin; Args.new.freeze.both; rescue FrozenError; puts "frozen"; end

# The class's own raise, frozen? and class are not asked.
class Own
  def raise(*) = :mine
  def frozen? = false
  def class = 5
  def inspect = "own"
  def fix = define_singleton_method(:q) { 1 }
end
try { Own.new.fix }
begin; Own.new.freeze.fix; rescue FrozenError => e; puts e.message; end

# `&expr` is converted behind a method argument too, where nil is taken.
class Converted
  def to_proc = (puts "to_proc"; -> { 2 })
end
class Failing
  def to_proc = raise(IOError, "to_proc failed")
end
class Behind
  def body = (puts "body"; -> { 1 })
  def with(x) = define_singleton_method(:q, body, &x)
  def alone(x) = define_singleton_method(:q, &x)
  def number = define_singleton_method(:q, body, &3)
  def none = define_singleton_method(:q, body, &nil)
  def none_alone = define_singleton_method(:q, &nil)
  def symbol = define_singleton_method(:q, body, &:size)
  def object = define_singleton_method(:q, body, &Converted.new)
  def failing = define_singleton_method(:q, body, &Failing.new)
end
def try_convert
  yield
rescue NotImplementedError, TypeError, ArgumentError, IOError => e
  puts e.class
end
try_convert { Behind.new.with([nil, 3][ARGV.size]) }
try_convert { Behind.new.with([3, nil][ARGV.size]) }
try_convert { Behind.new.alone([nil, 3][ARGV.size]) }
try_convert { Behind.new.number }
try_convert { Behind.new.none }
try_convert { Behind.new.none_alone }
try_convert { Behind.new.symbol }
try_convert { Behind.new.object }
try_convert { Behind.new.failing }

# A String is no Proc, and a splat may hold the method argument.
class Corners
  def string = define_singleton_method(:q, &"bad")
  def string_behind = define_singleton_method(:q, -> { 1 }, &"bad")
  def splat = define_singleton_method(*[:q, -> { 1 }], &nil)
end
try_convert { Corners.new.string }
try_convert { Corners.new.string_behind }
try_convert { Corners.new.splat }

# Classes under another name whose instances are plain objects.
Pair = Struct.new(:x)
class Named < Pair
  def fix = define_singleton_method(:q) { 7 }
end
Problem = StandardError
class Wrong < Problem
  def fix = define_singleton_method(:q) { 7 }
end
try_convert { Named.new(1).fix }
try_convert { Wrong.new.fix }

# With no method argument in the splats and no block the call raises
# ArgumentError, each argument run once and in order.
class Empty
  def list(n, *r) = (puts "list #{n}"; r)
  def name = (puts "name"; :q)
  def none = (puts "none"; nil)
  def literal = define_singleton_method(:q, *[], &nil)
  def two = define_singleton_method(name, *list(1), *list(2), &none)
  def held = define_singleton_method(name, *list(1), *list(2, -> { 1 }), &none)
  def named = define_singleton_method(*list(1, :q), &nil)
  def sent = send(:define_singleton_method, :q, *list(1), &nil)
  def passed = define_singleton_method(:q, *list(1), &-> { 1 })
  def number = define_singleton_method(:q, *list(1), &3)
  def no_block = define_singleton_method(:q, *list(1))
  def name_alone = define_singleton_method(:q)
end
def try_empty
  yield
rescue NotImplementedError, TypeError => e
  puts e.class
rescue ArgumentError => e
  puts e.message
end
empty = Empty.new
try_empty { empty.literal }
try_empty { empty.two }
try_empty { empty.held }
try_empty { empty.named }
try_empty { empty.sent }
try_empty { empty.passed }
try_empty { empty.number }
try_empty { empty.no_block }
try_empty { empty.name_alone }
try_empty { empty.freeze.literal }
