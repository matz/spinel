# A table of names made through `tr` with a multibyte character in either
# operand: `tr` translates characters, which the fold reads byte by byte only
# for ASCII, so the table is not folded, and the loop over it is an
# attr_accessor with a name no literal spells: refused.
class Config
  A = %w[a-b]
  B = A.map { |v| :"#{v.tr("-", "é")}" }
  B.each { |v| attr_accessor v }
  p instance_methods(false).sort
end
