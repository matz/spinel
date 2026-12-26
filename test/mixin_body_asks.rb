# A class body that asks about a module its next statement includes
module One; def one = 1; end
module Two; def two = 2; end

class A
  include One
  p include?(Two), self < Two, ancestors.include?(Two), method_defined?(:two)
  include Two
  p include?(Two), self < Two, ancestors.include?(Two), method_defined?(:two)
end
p A.new.two

class B
  def self.setup = p([include?(Two), new.respond_to?(:two)])
  setup
  include Two
  setup
end
p B.new.two

module M
  def self.included(b) = p([:m, b.include?(N), b.include?(One)])
end
module N
  def self.included(b) = p([:n, b.include?(M), b.include?(One)])
end
class C
  include One, M, N
end
p C.ancestors.first(4)
