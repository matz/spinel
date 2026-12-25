# A rescue clause asks each operand `===` of the exception, so a module or
# class with its own `===` decides what the clause catches.
module Said
  def self.===(e) = e.message == "said"
end

module Ends
  def ===(e) = e.message.end_with?("!")
end

module Shout
  extend Ends
end

module Never
  class << self
    def ===(e) = nil
  end
end

Alias = Said

class Picky < StandardError
  def self.===(e) = e.message.start_with?("p")
  def extra = 7
end

class Pickier < Picky; end

LIST = [Said, IOError]

def pick = Said

def constant(m)
  raise m
rescue Never
  "never"
rescue Alias, Shout => e
  "own #{e.message}"
rescue => e
  "other #{e.message}"
end

def splat(k, m)
  raise k, m
rescue *LIST => e
  "list #{e.class}"
rescue => e
  "other #{e.class}"
end

def computed(m)
  raise m
rescue pick
  "picked #{$!.message}"
rescue RuntimeError
  "other"
end

def typed(m)
  raise Pickier, m
rescue Picky => e
  "picky #{e.class} #{e.extra}"
rescue StandardError
  "other"
end

def classes(k)
  yield
rescue *k => e
  "caught #{e.class}"
rescue Exception => e
  "passed #{e.class}"
end

p constant("said"), constant("hey!"), constant("no")
p splat(RuntimeError, "said"), splat(EOFError, "x"), splat(TypeError, "y")
p computed("said"), computed("no")
p typed("p1"), typed("q1")
p classes([ZeroDivisionError]) { 1 / 0 }
p classes([IOError]) { raise EOFError, "e" }
p classes([SystemCallError]) { File.open("/nonexistent/x") }
p classes([KeyError, IndexError]) { {}.fetch(:a) }
p classes([]) { raise "g" }
p classes(TypeError) { raise TypeError, "h" }
begin
  classes([1]) { raise "x" }
rescue TypeError => e
  p e.message
end

class Kind
  def self.===(e) = super
end

module Plain
  def self.===(e) = super
end

class Tagged < StandardError
  include Plain
end

def kind = Kind

def inherited
  begin
    raise "b"
  rescue kind
    "kind"
  end
rescue => e
  "#{e.class} #{e.message}"
end

def mixed
  raise Tagged, "t"
rescue Plain => e
  "plain #{e.class}"
end

def odd(v)
  begin
    raise "b"
  rescue v
    "caught"
  end
rescue TypeError => e
  e.message
rescue => e
  "passed #{e.class}"
end

def literal
  begin
    raise "b"
  rescue "s"
    "caught"
  end
rescue TypeError => e
  e.message
end

p inherited, mixed, literal
p odd(1), odd(:s), odd(nil), odd("s"), odd(2.5), odd([RuntimeError])

# `super` is Module#=== in the other ways of writing the method too.
class Opened
  class << self
    def ===(e) = super
  end
end

class Named; end

def Named.===(e) = super

class Later; end

class << Later
  def ===(e) = super(e)
end

class Heir < Opened; end

def pass_by(k)
  begin
    raise "b"
  rescue k
    "caught"
  end
rescue => e
  "#{e.class} #{e.message}"
end

def listed(*ks)
  begin
    raise "b"
  rescue *ks
    "caught"
  end
rescue => e
  "#{e.class} #{e.message}"
end

p pass_by(Opened), pass_by(Named), pass_by(Later), pass_by(Heir)
p listed(Opened, Named), listed

# An object's own `===` leaves its `super` to the object's class, and a
# `rescue` of the object stays a TypeError.
class Eq; def ===(x) = true; end
PRED = Eq.new
def PRED.===(x) = super
OTHER = Eq.new
class << OTHER
  def ===(x) = super(x)
end
NOT_A_CLASS = Object.new
def NOT_A_CLASS.===(e) = true

def object_operand
  begin
    raise "b"
  rescue NOT_A_CLASS
    "caught"
  end
rescue TypeError => e
  e.message
end

p PRED === 0, OTHER === 0, object_operand

# `super` with a splat, or in a block, hands on what it is given.
class Splatted
  def self.===(e) = super(*[e])
end

class Mapped
  def self.===(e) = [1].map { super }.first
end

class Negated
  def self.===(e) = [2].any? { |x| !super }
end

p Splatted === Splatted.new, Splatted === 1
p Mapped === Mapped.new, Mapped === 1
p Negated === Negated.new, Negated === 1

# A body may define Module and TypeError of its own.
module Shadows
  Module = String
  TypeError = Integer

  def self.run
    begin
      begin
        raise "said"
      rescue *[Said]
        p :listed
      end
      begin
        raise "said"
      rescue *[1]
        p :no
      end
    rescue ::TypeError => e
      p e.class
    end
  end
end
Shadows.run

class Defined < StandardError
  class << self
    define_method(:===) { |e| e.message == "d" }
  end
end

def by_define_method
  raise "d"
rescue Defined
  "defined"
rescue => e
  "other"
end

p by_define_method

# The binding of an exception class with state keeps that class's layout.
module Plainly
  class Held < StandardError
    def self.===(e) = e.message == "never"
  end
end

module Stateful
  class Held < StandardError
    attr_accessor :state
  end
end

def held
  raise Stateful::Held, "h"
rescue Stateful::Held => e
  e.state = "a" * 40
  GC.start
  [e.class, e.state.size]
end

p held

# A mixin that may bring a `===` leaves the `super` alone.
module Refuses
  def ===(e) = false
end
RefusesToo = Refuses

module Wraps
  include Refuses
end

class ByAlias
  extend RefusesToo
  def self.===(e) = !super
end

class ByWrap
  extend Wraps
  def self.===(e) = !super
end

class ByParent
  extend Refuses
end

class ByChild < ByParent
  def self.===(e) = !super
end

p ByAlias === ByAlias.new, ByWrap === ByWrap.new, ByChild === ByChild.new

# A clause that binds nothing asks the class, whatever state it has.
class Turned < StandardError
  attr_accessor :state
  def self.===(_e) = false
end

def turned
  raise Turned, "u"
rescue Turned
  "wrong"
rescue
  "expected"
end

p turned

# A shadowing block and a `define_method` hand on the argument.
class Shadowed
  def self.===(e) = [Shadowed.new].any? { |e| super }
end

class Blocked
  class << self
    define_method(:===) { |e| super(e) }
  end
end

p Shadowed === Shadowed.new, Shadowed === 1
p Blocked === Blocked.new, Blocked === 1

# `Module.new` under a name the program defines makes an object, whose own
# `===` leaves its `super` to the object's class.
class Never2; def ===(x) = false; end
module Scope
  Module = Never2
  NAMED = Module.new
  def NAMED.===(x) = super
  OPENED = Module.new
  class << OPENED
    def ===(x) = super(x)
  end
end
p Scope::NAMED === 0, Scope::OPENED === 0

# A clause that runs before the `def` of `===` matches by class.
module Late; end
begin
  raise "x"
rescue Late
  p :late
rescue => e
  p :other
end
module Late
  def self.===(e) = e.message == "x"
end
begin
  raise "x"
rescue Late
  p :late
rescue => e
  p :other
end

# Behind a splat or a computed operand, a `===` with a `super` the class
# value cannot run matches by class.
class Reopened < StandardError; end
class Reopened
  def self.===(e) = super
end
REOPENED = [Reopened, KeyError]
def reopened = Reopened
[REOPENED, reopened].each do |k|
  begin
    raise Reopened, "k"
  rescue *k
    p :own
  end
  begin
    raise TypeError, "k"
  rescue *k
    p :own
  rescue => e
    p :other
  end
end

# An inherited `===` that writes an instance variable matches by class.
class Seeing < StandardError
  def self.===(e) = ((@seen = e.message) == "x")
end
class Sees < Seeing; end
begin
  exit(3)
rescue Sees
  p :own
rescue SystemExit => e
  p e.status
end

# A `===` whose body gives no value: it builds, asked or not.
module Nameless
  def self.===(e) = (e.nope)
end
module Quits
  def self.===(e) = (exit 3)
end
module Extends
  def ===(e) = (throw :z)
end
module Extended; extend Extends; end
begin
  raise "x"
rescue RuntimeError
  p :rt
rescue Nameless
  p :own
rescue Quits
  p :own
end
p(catch(:q) { begin; throw :q, 4; rescue Nameless; 5; end })
begin
  begin
    raise "x"
  rescue Extended
    p :own
  end
rescue UncaughtThrowError => e
  p e.tag
end
begin
  begin
    raise "x"
  rescue *[Nameless]
    p :own
  end
rescue NoMethodError => e
  p :nomethod
end
