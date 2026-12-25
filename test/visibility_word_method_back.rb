# A visibility word takes a method that came back after an undef, or that a builtin module gives.
class A
  def self.x = 1
  def y = 2
end
class B < A
  class << self; undef_method :x; end
  undef_method :y
end
class H < B
  define_singleton_method(("x" + "").to_sym) { 6 }
  private_class_method :x
end
class I < B
  def self.put = class << self; def x = 7; end
  put
  public_class_method :x
end
class J < B
  send(:define_singleton_method, :x) { 8 }
  public_class_method :x
  send(:define_method, :y) { 9 }
  public :y
end
puts "back"

class K
  class << self
    include Comparable
    private :between?
  end
  extend Enumerable
  def self.each = yield(1)
end
class L < K; private_class_method :max; end
puts "builtin"
begin; L.max; rescue NoMethodError => e; puts e.message; end

# a word that changed the visibility gave the class an entry of its own, which the parent's undef leaves
class P
  def go = 1
  def self.run = 2
end
class Q < P
  private :go
  private_class_method :run
end
class R < Q; end
module M; def lift = 4; end
class S; include M; private :lift; end
class P
  undef_method :go
  class << self; undef_method :run; end
end
module M; undef_method :lift; end
class Q
  public :go
  public_class_method :run
end
class R; protected :go; end
class S; protected :lift; end
puts "own entry"

# a builtin module that comes after the word gives it no method
class T
  begin; private_class_method :max; rescue NameError => e; puts e.message; end
  extend Enumerable
  def self.each = yield(1)
end
class U < T
  class << self; private :max; end
end
begin; U.max; rescue NoMethodError => e; puts e.message; end
