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
