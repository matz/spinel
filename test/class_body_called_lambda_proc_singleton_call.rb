# A def in Proc's class << self gives Proc.call, not Proc#call, so the
# literal still runs and its word applies.
class Proc
  class << self
    def call(*) = :single
  end
end
class D
  V = -> { private; 5 }.call
  def g = 1
end
p D::V, D.private_method_defined?(:g)
# A method in Proc's class << self that runs define_method gives Proc#[]
# itself, so the literal stays as written and Proc#[] runs.
class Proc
  class << self
    def setup = define_method(:[]) { |*| :mine }
  end
end
Proc.setup
class E
  W = -> { private; 5 }[]
  def g = 1
end
p E::W, E.private_method_defined?(:g)
