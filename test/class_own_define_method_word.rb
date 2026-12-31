# A class's own define_method, alias_method or private_constant runs for a call in the class's body, and its super
# reaches Module's.
class Base
  def self.define_method(name, &body)
    (@made ||= []) << name
    super(:"x_#{name}", &body)
  end
  def self.made = @made
  def self.alias_method(to, from)
    @aliases = [to, from]
    super
  end
  def self.aliases = @aliases
end
class A < Base
  k = 5
  name = "loc"
  define_method(:one) { |a, b = 2| [a, b, k, name] }
  define_method("two") { self.class }
  def three = 3
  alias_method :four, :three
end
p A.made, A.new.x_one(1), A.new.x_two, A.aliases, A.new.four
p A.new.respond_to?(:one)
class B
  def self.define_method(name) = (@log ||= []) << name
  def self.alias_method(*a) = nil
  def self.log = @log
  def z = 1
  define_method(:q) { 1 }
  alias_method :zz, :z
end
p B.log, B.new.respond_to?(:q), B.new.respond_to?(:zz)
class C
  def self.private_constant(*names)
    (@hidden ||= []).concat(names)
    super
  end
  def self.hidden = @hidden
  X = 1
  Y = 2
  private_constant :X, :Y
  def x = X + Y
end
p C.hidden, C.new.x
begin; C::X; rescue NameError => e; puts e.message; end
class D
  def self.define_method(name, &b)
    m = super
    @last = m
    m
  end
  def self.last = @last
  define_method(:r) { 8 }
end
p D.last, D.new.r
class E
  def self.define_method(name, *rest, &body)
    puts "define #{name}"
    super
  end
end
class F < E
  %w[a b].each { |n| define_method(n) { n * 2 } }
  define_method(:c) { 3 }
end
p F.new.a, F.new.b, F.new.c
class G
  def self.define_method(name)
    (@l ||= []) << name
    super
  end
  def self.l = @l
  define_method(:r) { 8 }
end
class H < G
  define_method(:s) { 9 }
end
p G.l, H.l, G.new.r, H.new.s, H.new.r
