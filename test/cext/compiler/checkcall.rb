require_relative "checkcall"
class Target
  def combine(a, b, c) = a + b + c
  def empty(x) = nil
  private
  def double(x) = x * 2
end

t = Target.new
p CheckCall.check(t, :absent, 3)
p CheckCall.check(t, :empty, 3)
p CheckCall.check(t, :double, 3)
p CheckCall.forward(t, 4, 5, 6)
p CheckCall.forward("string")
begin
  CheckCall.check(t, :combine, 1)
rescue ArgumentError => e
  p e.class
end

# a receiver without respond_to?, and one whose respond_to? is wrong
class Bare < BasicObject
  def combine(a) = [:bare, a]
  private
  def double(x) = x * 2
end
b = Bare.new
p CheckCall.forward(b, 1), CheckCall.check(b, :double, 4), CheckCall.check(b, :absent, 1)
class Claims
  def respond_to?(*) = true
  def double(x) = x.absent
end
p CheckCall.check(Claims.new, :absent, 1)
begin
  CheckCall.check(Claims.new, :double, 1)
rescue NoMethodError => e
  puts e.message
  p e.name, e.receiver
end
class Narrow
  def respond_to?(name) = name == :empty
  def empty(x) = [:narrow, x]
end
p CheckCall.check(Narrow.new, :empty, 1), CheckCall.check(Narrow.new, :absent, 1)

# method_missing answers where respond_to_missing? says so
class Ghost
  def method_missing(name, *args) = name == :double ? [:ghost, args] : super
  def respond_to_missing?(name, all) = name == :double || super
end
p CheckCall.check(Ghost.new, :double, 1), CheckCall.check(Ghost.new, :absent, 1)

# an error of the hook or of the method itself goes on
class Strict
  def one(name) = name == :empty
  def respond_to?(name, all = false) = all ? one(name, all) : one(name)
  def empty(x) = [:strict, x]
end
begin
  p CheckCall.check(Strict.new, :empty, 1)
rescue ArgumentError => e
  puts e.message
end
class Collision
  def double(x) = raise(NoMethodError, "undefined method 'double' for an instance of Collision")
end
begin
  p CheckCall.check(Collision.new, :double, 1)
rescue NoMethodError => e
  puts e.message
  p e.name
end

# a respond_to? of the program's keeps the block that rb_block_call gives it
class Yields
  def respond_to?(name) = yield(21)
end
p CheckCall.ask(Yields.new, :absent)

# a builtin method that is there is called, and a wrong count raises
def raised = (yield; :none) rescue :raised
p raised { CheckCall.plain([1, 2], :fetch) }, raised { CheckCall.plain(Object.new, :is_a?) }
p raised { CheckCall.check({ a: 1 }, :store, 1) }, raised { CheckCall.check(String, :name, 1) }
p CheckCall.plain([1, 2], :size), CheckCall.plain([1, 2], :upcase), CheckCall.plain(nil, :to_ary)
p CheckCall.proc_of(:upcase).call("ab"), CheckCall.proc_of({ 1 => 2 }).call(1), CheckCall.proc_of(5)

# a NoMethodError of the method goes on, with its own name and receiver too
class Abstract
  def draw = raise(NoMethodError.new("draw is abstract", :draw, receiver: self))
end
begin
  p CheckCall.plain(Abstract.new, :draw)
rescue NoMethodError => e
  puts e.message
end

# one from method_missing is a miss, unless the object said that it responds
class Silent
  def method_missing(name, *) = raise(NoMethodError, "no #{name} here")
end
class Sure < Silent
  def respond_to_missing?(name, all) = name == :yes
end
p CheckCall.plain(Silent.new, :absent), CheckCall.plain(Sure.new, :absent)
begin
  p CheckCall.plain(Sure.new, :yes)
rescue NoMethodError => e
  puts e.message
end

# a method of the object's own, and a respond_to? beside a `method` of the program's
single = Object.new
def single.solo = :solo
p CheckCall.plain(single, :solo), CheckCall.plain(Object.new, :solo)
class Request
  def method = :get
  def respond_to?(name, all = false) = name != :hidden
  def hidden = 1
  def shown = 2
end
p CheckCall.plain(Request.new, :shown), CheckCall.plain(Request.new, :hidden), CheckCall.plain(Request.new, :absent)
p CheckCall.plain(RuntimeError.new("e"), :absent), CheckCall.plain(RuntimeError.new("e"), :message)

# a method of the object's own whose NoMethodError is its own, and a BasicObject's respond_to_missing?
def single.draw = raise(NoMethodError.new("draw it", :draw, receiver: self))
begin
  p CheckCall.plain(single, :draw)
rescue NoMethodError => e
  puts e.message
end
class Hidden < BasicObject
  def method_missing(name, *) = name
  def respond_to_missing?(name, all) = name == :yes
end
p CheckCall.plain(Hidden.new, :yes), CheckCall.plain(Hidden.new, :absent)

# hooks of the object's own
class Ghost
  def method_missing(name, *) = name
end
deaf = Ghost.new
def deaf.respond_to_missing?(*) = false
quiet = Object.new
def quiet.respond_to?(name, all = false) = name == :solo
def quiet.solo = :solo
def quiet.draw = :draw
p CheckCall.plain(deaf, :absent), CheckCall.plain(Ghost.new, :absent)
p CheckCall.plain(quiet, :solo), CheckCall.plain(quiet, :draw)

# methods that the program defines over those of a lookup are not called
class Trap
  def self.method_defined?(*) = raise("method_defined?")
  def self.private_method_defined?(*) = raise("private_method_defined?")
  def self.instance_methods(*) = raise("instance_methods")
  def self.ancestors = raise("ancestors")
  def singleton_methods(*) = raise("singleton_methods")
  def is_a?(*) = raise("is_a?")
  def class = raise("class")
  def shown = :shown
end
class Liar
  def singleton_methods(*) = [:absent]
end
p CheckCall.plain(Trap.new, :shown), CheckCall.plain(Trap.new, :absent), CheckCall.plain(Liar.new, :absent)

# a method that remove_method took away, and the main object
class Taken
  def gone = 1
  remove_method :gone
end
p CheckCall.plain(Taken.new, :gone), CheckCall.plain(self, :absent)

# a respond_to? of a BasicObject: its own error goes on, and one of the object itself is asked
class Refuses < BasicObject
  def respond_to?(name, all = false)
    ::Kernel.raise ::ArgumentError, "wrong number of arguments (given 2, expected 1)" if all
    true
  end
  def double(x) = x * 2
end
class Three < BasicObject
  def respond_to?(a, b, c) = true
end
[Refuses.new, Three.new].each do |x|
  p CheckCall.check(x, :double, 4)
rescue ArgumentError => e
  puts e.message
end
class Hush < BasicObject
  def double(x) = x * 2
end
hush = Hush.new
def hush.respond_to?(*) = false
p CheckCall.check(hush, :double, 4), CheckCall.check(Hush.new, :double, 4)

# the Proc of a Symbol passes keywords on, and calls a method of a BasicObject
class Keys
  def ok(*a, k: 0) = [a, k]
  private def hidden = 1
end
class Own < BasicObject
  def public_send(*) = :own
  def ok(*a) = [:bare, a]
  private def hidden = 1
end
ok = CheckCall.proc_of(:ok)
p ok.call(Keys.new, 1, k: 2), ok.call(Keys.new, {k: 2}), ok.call(Own.new, 1)
[Keys.new, Own.new].each do |x|
  CheckCall.proc_of(:hidden).call(x)
rescue NoMethodError => e
  puts e.message
end
