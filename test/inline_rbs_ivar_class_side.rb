# `@rbs @x: T` declares the variable of an instance. The class object's own of
# the name is another variable, which the declaration says nothing about.
class Flag
  # @rbs @d: bool

  def initialize = @d = false
  def d = @d
  def self.d = @d

  def self.d=(v)
    @d = v
  end
end
p Flag.d
Flag.d = [1]
p Flag.d, Flag.new.d

# written the declared type: nil until then
class Switch
  # @rbs @on: bool

  def initialize = @on = false
  def on = @on
  def self.on! = @on = true
  def self.on = @on
end
p Switch.on
Switch.on!
p Switch.on, Switch.new.on

# in the class body, by `||=`, by a multiple assignment, a boxed value
class Body
  # @rbs @n: Integer

  @n = :body
  def initialize = @n = 3
  def n = @n
  def self.n = @n
end
p Body.n, Body.new.n

class Memo
  # @rbs @n: Integer

  def initialize = @n = 3
  def n = @n
  def self.go = @n ||= "late"
end
p Memo.go, Memo.new.n

class Multi
  # @rbs @f: Float

  def initialize = @f = 1.5
  def f = @f

  def self.set
    @f, y = 7, 2
    [@f, y]
  end
end
p Multi.set, Multi.new.f

class Boxed
  # @rbs @n: Integer

  def initialize = @n = 3
  def n = @n
  def self.set(v) = @n = v
  def self.n = @n
end
Boxed.set([1, "a", nil][ARGV.size + 1])
p Boxed.n, Boxed.new.n

# a container filled after the write
class Pool
  # @rbs @list: Array[Integer]

  def initialize = @list = [1]
  def list = @list

  def self.add(v)
    @list ||= []
    @list << v
  end
end
p Pool.add("x"), Pool.add(:y), Pool.new.list

# a subclass's class object, a module's own, and a reflective write
class Base
  # @rbs @d: Integer

  def initialize = @d = 3
  def d = @d
end

class Sub < Base
  def self.set(v) = @d = v
  def self.d = @d
end
Sub.set("q")
p Sub.d, Sub.new.d, Base.new.d

module Mixed
  # @rbs @d: Integer

  def go = @d = 3
  def self.set = @d = "x"
  def self.d = @d
end

class User
  include Mixed
end
Mixed.set
p Mixed.d, User.new.go

class Reflect
  # @rbs @d: Integer

  def initialize = @d = 3
  def d = @d
  def self.x = instance_variable_get(:@d)
end
Reflect.instance_variable_set(:@d, "q")
p Reflect.x, Reflect.new.d
