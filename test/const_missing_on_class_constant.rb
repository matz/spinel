# A class's const_missing takes the constants its lookup does not find, as
# in CRuby: `K::X`, a bare read in K's body and methods (the lexical scopes,
# then the ancestors, then Object come first), a hook inherited or extended
# from a module, `K::A::B` through a module the hook answers, and a constant
# assigned later or under a condition while it is not there. defined? never
# calls the hook. A hook on a builtin (`def Float.const_missing`) leaves the
# builtin's own constants and the other classes' hooks as they are.
def Float.const_missing(n) = "float #{n}"
TOP = :top
module Mix
  MX = :mix
end
module Inner
  B = 42
end
class K
  include Mix
  OWN = :own
  def self.const_missing(n) = n == :A ? Inner : "k #{n}"
  class L
    def self.const_missing(n) = "l #{n}"
    def self.lex = [OWN, MX2, TOP]
  end
  def self.reads = [OWN, MX, TOP, NOPE]
  def reads = [OWN, MX, TOP, NOPE]
  p [OWN, MX, TOP, NOPE]
end
class Sub < K
  def self.reads = [OWN, MX, NOPE]
end
module Hook
  def const_missing(n) = "hook #{n}"
end
class E
  extend Hook
  def self.reads = [NOPE]
end
p K.reads, K.new.reads, K::L.lex, Sub.reads, Sub::NOPE, E.reads, E::NOPE
p K::A::B, K::NOPE, K::OWN
p defined?(K::NOPE), defined?(K::OWN), defined?(Sub::NOPE)
class K
  def self.late = [LATE, COND]
end
p K.late
K::LATE = :late
class K
  COND = :cond if ARGV.size > 0
end
p K.late, K::LATE, K::COND
p Float::NOPE, Float::DIG
