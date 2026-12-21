# `alias eql? ==` where the == is a module's, not the core Comparable's
module Never
  define_method(:==) { |o| false }
end
class A
  include Comparable
  include Never
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
p({ A.new => 1 }[A.new], A.new == A.new)

# a module with an == that the class does not include changes nothing, one it
# takes through another module or in a later body of its superclass does
module Mid
  include Never
end
class B
  include Comparable
  include Mid
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
class Par
  include Comparable
  def <=>(o) = 0
  def hash = 0
end
class Par
  include Never
end
class Kid < Par
  alias eql? ==
end
class Free
  include Comparable
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
p({ B.new => 1 }[B.new], { Kid.new => 1 }[Kid.new], { Free.new => 1 }[Free.new])

# the alias keeps the visibility of ==, whatever section it is in
class Priv
  include Comparable
  def <=>(o) = 0
  def hash = 0

  private

  alias eql? ==
end
p({ Priv.new => 1 }[Priv.new], Priv.new.eql?(Priv.new), Priv.new.respond_to?(:eql?))
