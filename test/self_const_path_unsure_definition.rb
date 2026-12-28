# `self::X` and `defined?(self::X)` in a class method, where X is defined in
# the class under a condition or later, and the top level has an X too: a
# path does not go on to the top level, while const_get does.
class Type; end
X = 9
module M
  class A
    class Type; end
    X = 2
  end
  class Late
    def self.type = defined?(self::Type)
    def self.x = defined?(self::X)
    def self.read = self::X
    def self.got = const_get(:X)
    def on_class = [defined?(self.class::Type), defined?(self.class::X)]
  end
end
unless ARGV.empty?
  class M::Late
    class Type; end
    X = 1
  end
end
class Sub < M::Late; end
class SubOwn < M::Late
  class Type; end
  X = 3
end

def try
  p yield
rescue NameError => e
  puts e.message
end

p M::Late.type, M::Late.x, M::Late.new.on_class
p Sub.type, SubOwn.type, SubOwn.x, SubOwn.read
try { M::Late.read }
try { Sub.read }
p M::Late.got

# an ancestor's definition is found where the class's own did not run
class Base
  Y = 4
end
module Mixed
  Z = 5
end
class Under < Base
  include Mixed
  Y = 1 if ARGV.size > 0
  Z = 1 if ARGV.size > 0
  def self.y = [defined?(self::Y), self::Y]
  def self.z = [defined?(self::Z), self::Z]
end
p Under.y, Under.z

# before and after the definition
class Order
  def self.asked = defined?(self::W)
  def self.read = self::W
  p asked
  W = 7
  p asked, read
end

# taken
class Taken
  V = 8 if ARGV.empty?
  def self.v = [defined?(self::V), self::V]
end
p Taken.v

# a private one is not reached by a path of an inheriting class
class Hidden
  P = 1
  private_constant :P
  def self.asked = defined?(self::P)
end
p Hidden.asked
