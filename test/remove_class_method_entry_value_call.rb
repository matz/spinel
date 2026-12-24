# remove_method takes the entry private gave a class method, and a call through a value finds the parent's.
class C
  def self.x = 1
  def self.y = 2
end
module N; def x = super + 10; end
class F < C; class << self; private :x; end; end
class F; class << self; remove_method :x; end; end
class I < C
  class << self
    prepend N
    private :y
    remove_method :y
  end
end
p F.x
k = I
p k.y, k.x

# a word that ran twice in a block
class J < C; class << self; 2.times { private :y }; end; end
class J; class << self; remove_method :y; end; end
p J.y
