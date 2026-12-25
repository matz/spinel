# After an undef_method or a remove_method, `method(:m)` raises NameError
# where the lookup finds no method, and a call in a block raises too.
def failure
  yield
rescue NameError => e
  [e.class, e.name, e.message]
end
def write(o) = (o.x = 3)

class Reader
  def initialize = @x = 5
  attr_reader :x
end
o1 = Reader.new
p o1.x, o1.method(:x).call
class Reader; undef_method :x; end
begin; p o1.x; rescue NoMethodError => e; p e.name; end
begin; p o1.method(:x).call; rescue NameError => e; p e.class, e.message; end
p failure { o1.method(:x).call }

class Writer
  attr_writer :x
  def get = @x
end
o2 = Writer.new
name = [:x=, :other][ARGV.size]
p write(o2), o2.send(name, 4), o2.get
class Writer; remove_method :x=; end
p failure { o2.send(name, 5) }
p failure { o2.send(:x=, 5) }
p failure { o2.x = 5 }
p failure { write(o2) }
p o2.get

class Defined
  def x = 1
end
o3 = Defined.new
p o3.x
class Defined; undef_method :x; end
p failure { o3.method(:x) }
p failure { o3.x }

class Dropped
  def x = 1
end
o4 = Dropped.new
p o4.x
class Dropped; remove_method :x; end
p failure { o4.x }
p failure { o4.method(:x) }

# The writer of the superclass answers once the accessor is gone.
class Base
  def x=(v)
    puts "base #{v}"
  end
end
class Derived < Base
  attr_writer :x
end
o5 = Derived.new
class Derived; remove_method :x=; end
p write(o5)

# In a block too, method_missing takes the call.
class Hooked
  attr_writer :x
  def get = @x
  def method_missing(name, *args) = p([:missing, name, args])
  def respond_to_missing?(name, all = false) = true
end
o6 = Hooked.new
p write(o6)
class Hooked; undef_method :x=; end
p failure { o6.x = 4 }, o6.get

# A kept block runs after a mixin or a def that gives the method back.
module Pre
  def x = :pre
end
module Inc
  def x = :inc
end
module Ext
  def x = :ext
end
module Hid
  def x = :hid
end
module Sup
  def x = :sup
end
module Ear
  def x = :ear
end
class Shell
end
class Prepended
  def x = 1
  undef_method :x
end
class Included
  def x = 1
  remove_method :x
end
class Extended
  def x = 1
  remove_method :x
end
class Hidden
  def x = 1
  undef_method :x
end
class Reopened
  def x = 1
  undef_method :x
end
class Earlier
  def x = 1
  undef_method :x
  prepend Ear
end
class Above < Shell
  def x = 1
  remove_method :x
end
PREPENDED = proc { failure { Prepended.new.method(:x).call } }
@included = proc { failure { Included.new.method(:x).call } }
extended = -> { failure { Extended.new.method(:x).call } }
HIDDEN = proc { failure { Hidden.new.method(:x).call } }
reopened = -> { failure { Reopened.new.method(:x).call } }
EARLIER = proc { failure { Earlier.new.method(:x).call } }
@above = proc { failure { Above.instance_method(:x).bind(Above.new).call } }
class Prepended; prepend Pre; end
class Included; include Inc; end
class Extended; extend Ext; end
class Hidden; include Hid; end
class Reopened; def x = :again; end
class Shell; include Sup; end
p PREPENDED.call, @included.call, extended.call, HIDDEN.call
p reopened.call, EARLIER.call, @above.call

# A block that a method of the program keeps, and an accessor after the removal.
def keep(&b) = @kept = b
class Accessed
  def x = 1
  remove_method :x
end
keep { Accessed.new.x }
class Accessed; attr_reader :x; end
p @kept.call

# A presence test in a kept block, of an object that later has a method of its own.
class Single
  def m = 1
end
single = Single.new
SINGLE = -> { p [single.respond_to?(:m), defined?(single.m), Single.method_defined?(:m)] }
SINGLE.()
class Single; remove_method :m; end
def single.m = 2
SINGLE.()

class Above2; def m = 1; end
class Below2 < Above2; def z = 0; end
module Own2; def m = 3; end
below = Below2.new
BELOW = -> { p below.respond_to?(:m) }
BELOW.()
class Above2; remove_method :m; end
BELOW.()
below.extend(Own2)
BELOW.()
