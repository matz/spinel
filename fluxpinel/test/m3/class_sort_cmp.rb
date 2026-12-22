# Array#sort, min, max and minmax on Class and Module values: custom
# singleton <=>, extended module <=>, and Module#<=> ancestor ordering.

# Builtin class hierarchy ordering via Module#<=>
p [:hierarchy, [Object, Integer, Numeric].sort]
p [:hierarchy_minmax, [Object, Integer, Numeric].min, [Object, Integer, Numeric].max]

# Module inclusion hierarchy ordering
module M1; end
module M2; include M1; end
p [:mod_hierarchy, [M1, M2].sort]

# Inherited singleton <=> on a base class (Rails::Railtie pattern)
class RailtieBase
  class << self
    attr_accessor :load_order

    def <=>(other)
      load_order <=> other.load_order
    end
  end
end

class R3 < RailtieBase; self.load_order = 3; end
class R1 < RailtieBase; self.load_order = 1; end
class R2 < RailtieBase; self.load_order = 2; end

p [:railtie_sort, [R3, R1, R2].sort]
p [:railtie_min_max, [R3, R1, R2].min, [R3, R1, R2].max, [R3, R1, R2].minmax]

# Singleton <=> from an extended module
module OrderByName
  def <=>(other)
    name <=> other.name
  end
end

class Zeta; extend OrderByName; end
class Alpha; extend OrderByName; end
class Mid; extend OrderByName; end

p [:extend_sort, [Zeta, Mid, Alpha].sort]

# Float and Bignum answers from custom <=>
class FltA
  def self.<=>(other)
    other == self ? 0.0 : -1.5
  end
end
class FltB
  def self.<=>(other)
    other == self ? 0.0 : 1.5
  end
end
p [:float_cmp, [FltB, FltA].sort]

class BigA
  def self.<=>(other)
    other == self ? 0 : -(1 << 80)
  end
end
class BigB
  def self.<=>(other)
    other == self ? 0 : (1 << 80)
  end
end
p [:big_cmp, [BigB, BigA].sort]

# Unrelated classes without custom <=> raise ArgumentError
class UnrelatedA; end
class UnrelatedB; end
begin
  [UnrelatedA, UnrelatedB].sort
  p [:unrelated, :unexpected]
rescue ArgumentError => e
  p [:unrelated, e.class, e.message]
end

# Custom <=> returning nil raises ArgumentError
class NilCmpA
  def self.<=>(_other); nil; end
end
class NilCmpB
  def self.<=>(_other); nil; end
end
begin
  [NilCmpA, NilCmpB].sort
  p [:nil_cmp, :unexpected]
rescue ArgumentError => e
  p [:nil_cmp, e.class, e.message]
end

# an undefined singleton <=>, a NaN, a Float, a Bignum or a Rational answer, and a non-numeric answer
def cmp_try
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message[0, 90]}"
end
class A; end
class B < A; class << self; undef_method :<=>; end; end
cmp_try { [B, A].sort }
cmp_try { [A, B].sort }
cmp_try { B <=> A }
class MM1 < A; class << self; undef_method :<=>; def method_missing(n, *a) = n == :<=> ? 1 : super; end; end
cmp_try { [MM1, A].sort }
cmp_try { [MM1, A].sort.map(&:name) }
class N1; def self.<=>(o) = Float::NAN; end
class N2; end
cmp_try { [N1, N2].sort }
cmp_try { [N2, N1].sort }
cmp_try { [N1, N2].min }
cmp_try { [N1, N2].max }
class F1; def self.<=>(o) = 0.5; end
class F2; def self.<=>(o) = -0.5; end
class F3; def self.<=>(o) = 2**70; end
class F4; def self.<=>(o) = -(2**70); end
class F5; def self.<=>(o) = nil; end
class F6; def self.<=>(o) = "x"; end
class F7; def self.<=>(o) = 1r; end
class Z; end
[F1, F2, F3, F4, F5, F6, F7].each do |f|
  cmp_try { [f, Z].sort.map(&:name) }
  cmp_try { [Z, f].sort.map(&:name) }
end
