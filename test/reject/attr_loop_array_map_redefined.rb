# A reopened Array with a `map` of its own: the table made by `map` over
# another is what that method answers, so it is not folded, and the loop over
# it is an attr_accessor with a name no literal spells: refused.
class Array
  def map = [:override]
end
class Config
  A = %w[x]
  B = A.map { |v| :"#{v}" }
  B.each { |v| attr_accessor v }
  p instance_methods(false).sort
end
