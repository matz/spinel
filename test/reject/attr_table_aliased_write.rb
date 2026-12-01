# A table written through an alias, `A = B = %w[a]`, changed through the
# other name: the write that gives the table is no plain literal, so neither
# the fold of a table made from it nor the loop over it reads it, and the
# attr_accessor with a name no literal spells is refused.
class Config
  A = B = %w[a]
  B[0] = "b"
  D = A.map { |v| :"#{v}" }
  D.each { |v| attr_accessor v }
  p instance_methods(false).sort
end
