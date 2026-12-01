# A class body's send of `constants`, by a literal or a computed name, lists
# the constants assigned so far, as a direct `constants` call there does:
# not the ones the body assigns after it.
class Lit
  SIZE = 3
  A = public_send(:constants)
  B = send("constants")
  LATE = 1
end
class Comp
  SIZE = 3
  def self.size_of = SIZE
  NM = %w[constants].first
  A = public_send(NM.to_sym)
  B = self.send(NM)
  LATE = 1
end
p Lit::A.sort, Lit::B.sort
p Comp::A.sort, Comp::B.sort
p Comp.constants.sort
