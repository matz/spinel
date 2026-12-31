# A visibility word takes what the run gives it: a value that is no name
# raises TypeError, the names ahead of it already changed
def show(k) = p(k.private_instance_methods(false).sort)

class Words
  def x = 1
  def y = 2
  def z = 3
  def self.none = nil
  def self.pick = ENV["NOPE"] ? :y : :x
  def self.both = ENV["NOPE"] ? [] : ["y", :z]
  begin
    private nil
  rescue TypeError => e
    p e.message
  end
  begin
    private 3
  rescue TypeError => e
    p e.message
  end
  begin
    private none
  rescue TypeError => e
    p e.message
  end
  begin
    private pick, none
  rescue TypeError => e
    p e.message
  end
  show self
  begin
    private [:y, 4, :z]
  rescue TypeError => e
    p e.message
  end
  show self
  public pick, :y
  show self
  private both
  show self
end
p((Words.new.y rescue $!.class), Words.new.x)

# inside a begin and an if, with constants
class Nested
  NAMES = %i[x y]
  ONE = :z
  def x = 1
  def y = 2
  def z = 3
  begin
    private(*NAMES)
    private ONE
  end
  if ENV["NOPE"]
    public NAMES
  else
    public ONE
  end
end
show Nested

# two constants in a row
class Consts
  NAMES = [:x, :y]
  ONE = :z
  def x = 1
  def y = 2
  def z = 3
  private NAMES
  private ONE
end
show Consts

# the class side
class Side
  def self.a = 1
  class << self
    def b = 2
    def c = 3
    def name_of(n) = n
  end
  private_class_method name_of(:a), name_of("b")
  begin
    private_class_method name_of(nil)
  rescue TypeError => e
    p e.message
  end
  public_class_method(*[:b])
end
p((Side.a rescue $!.class), Side.b, Side.c)

# a def among the argument's own
class Deco
  def self.memo(n) = n
  def self.nada(n) = nil
  private memo(def a = 1)
  begin
    private nada(def b = 2)
  rescue TypeError => e
    p e.message
  end
end
show Deco
p Deco.new.b

# names a constant outside the class holds
OUTER = %i[a b]
class Outer
  def a = 1
  def b = 2
  def c = 3
  private(*OUTER)
end
show Outer
