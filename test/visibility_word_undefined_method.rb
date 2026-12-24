# A visibility word that takes a method the class has undefined raises NameError.
class A
  def self.x = 1
  def self.w = 2
  def y = 3
end
class B < A
  class << self; undef_method :x; end
  undef_method :y, :to_s
end
class D < B
  begin; public_class_method :x; rescue NameError => e; puts e.message; end
  begin; private_class_method :w, :x; rescue NameError => e; puts e.message; end
  begin; class << self; public :x; end; rescue NameError => e; puts e.message; end
  begin; class << self; private :nope; end; rescue NameError => e; puts e.message; end
  begin; public :y; rescue NameError => e; puts e.message; end
  begin; private :to_s; rescue NameError => e; puts e.message; end
end
begin; D.w; rescue NoMethodError => e; puts e.message; end

# defined again, or from a module: there is a method
module M; def y = 4; end
class E1 < B
  def self.x = 5
  public_class_method :x
  include M
  public :y
end
p E1.x, E1.new.y

# an undef that does not run, and one after the word
class F < A
  class << self; undef x if ARGV.size > 3; public :x, :new, :name; end
end
class G < A
  public :y
  public_class_method :w
  undef_method :y
  class << self; undef_method :w; end
end
p F.x
begin; G.new.y; rescue NoMethodError => e; puts e.message; end

# a word that changes nothing makes no entry, so the parent's undef is met; one that changed it does
class P
  def stay = 1
  def go = 2
end
class Q < P
  public :stay
  private :go
end
class P; undef_method :stay, :go; end
begin
  class Q; private :stay; end
rescue NameError => e
  puts e.message
end
class Q; public :go; end
puts "own entry"

# a module prepended to the singleton class gives a word there no method
class V; class << self; prepend Enumerable; end; end
begin; class V; private_class_method :max; end; rescue NameError => e; puts e.message; end

# an undef in the singleton class hides what an extended module has, for a subclass too, and with the module extended again
class W; extend Comparable; end
class W; class << self; undef_method :clamp; end; end
begin; class W; private_class_method :clamp; end; rescue NameError => e; puts e.message; end
class W; extend Comparable; end
begin; class X < W; public_class_method :clamp; end; rescue NameError => e; puts e.message; end

# with the module included beside the prepend, a word finds none either
class Y; class << self; prepend Enumerable; include Enumerable; end; end
begin; class Y; private_class_method :max; end; rescue NameError => e; puts e.message; end
begin; class Y; public_class_method :min; end; rescue NameError => e; puts e.message; end

# a word in a method's body that runs ahead of the extend
class Z; def self.each = yield(4); def self.hide = private_class_method(:sum); end
begin; Z.hide; puts "none"; rescue NameError => e; puts e.message; end
class Z; extend Enumerable; end
p Z.sum
