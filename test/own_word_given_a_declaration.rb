# A visibility word of the class's own takes what the declaration it is given answers: the names of an attr_*, the
# name of a define_method or a def. What its super answers may be printed.
class Words
  def self.private(*n)
    p n
    super
  end
  private attr_reader :a, :b
  private attr_accessor :c
  def d = 1
  private def e = 2
  def initialize = (@a = 1; @b = 2; @c = 3)
  def all = [a, b, c, e]
end
k = Words.new
p((k.a rescue $!.message), ((k.c) rescue $!.message), k.all)
class Lists
  def self.private(*n)
    p n
    super
  end
  def a = 1
  def b = 2
  private [:a, :b]
  private %i[a]
end
p((Lists.new.a rescue $!.message), (Lists.new.b rescue $!.message))
class Shown
  def self.private(*n)
    puts "x", super
  end
  def self.public(*n) = p(super)
  def self.protected(*n)
    p super, n
    nil
  end
  def self.alias_method(a, b)
    puts super
  end
  def a = 1
  def b = 2
  private :a
  public :a, :b
  protected :b
  alias_method :c, :a
end
k = Shown.new
p k.a, (k.b rescue $!.message), k.c
module Mixed
  def self.private(*n)
    puts n.size
    super
  end
  private attr_reader :z
  private def y = z
  def x = y
end
class User; include Mixed; def initialize = @z = 4; end
p User.new.x, (User.new.z rescue $!.message)
class Each
  def self.private(*names)
    names.each { |n| puts n }
    super
  end
  def b = 2
  private def c = 3
  private :b
  private attr_reader :z
end
p((Each.new.c rescue $!.message), (Each.new.b rescue $!.message))
class Defines
  def self.define_method(name, &b)
    puts "own #{name}"
    super
  end
  private define_method(:zed) { 1 }
  define_method(:yy) { zed }
end
p((Defines.new.zed rescue $!.message), Defines.new.yy)
class Own
  def self.attr_reader(*n)
    p super
  end
  def self.define_method(n, &b)
    p super
  end
  attr_reader :a, :b
  define_method(:z) { 5 }
  private attr_reader :q
end
p Own.new.z, Own.new.a
