# A reopened String with a `tr` of its own: the names a table makes through
# `tr` are what that method answers, so the table is not folded, and the loop
# over it is an attr_accessor with a name no literal spells: refused.
class String
  def tr(a, b) = "override"
end
class Config
  A = %w[x-y]
  B = A.map { |v| :"#{v.tr("-", "_")}" }
  B.each { |v| attr_accessor v }
  p instance_methods(false).sort
end
