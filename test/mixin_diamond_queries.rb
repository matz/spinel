# Regression test for memoized/guarded mixin-graph walks across a 24-level
# diamond module hierarchy: covers is_a?, ===, case/when, Comparable/Enumerable
# precedence & queries, method_defined?/instance_methods, respond_to? on a
# reopened builtin, and negative (exhaustive-DAG) lookups.

module UnrelatedMod
  def unrelated_only; :no; end
end

module A0
  include Enumerable
  include Comparable

  def deep_tag; :a0; end
end

module B0
  def b_tag; :b0; end
end

module A1;  include A0;  include B0;  end; module B1;  include A0;  include B0;  end
module A2;  include A1;  include B1;  end; module B2;  include A1;  include B1;  end
module A3;  include A2;  include B2;  end; module B3;  include A2;  include B2;  end
module A4;  include A3;  include B3;  end; module B4;  include A3;  include B3;  end
module A5;  include A4;  include B4;  end; module B5;  include A4;  include B4;  end
module A6;  include A5;  include B5;  end; module B6;  include A5;  include B5;  end
module A7;  include A6;  include B6;  end; module B7;  include A6;  include B6;  end
module A8;  include A7;  include B7;  end; module B8;  include A7;  include B7;  end
module A9;  include A8;  include B8;  end; module B9;  include A8;  include B8;  end
module A10; include A9;  include B9;  end; module B10; include A9;  include B9;  end
module A11; include A10; include B10; end; module B11; include A10; include B10; end
module A12; include A11; include B11; end; module B12; include A11; include B11; end
module A13; include A12; include B12; end; module B13; include A12; include B12; end
module A14; include A13; include B13; end; module B14; include A13; include B13; end
module A15; include A14; include B14; end; module B15; include A14; include B14; end
module A16; include A15; include B15; end; module B16; include A15; include B15; end
module A17; include A16; include B16; end; module B17; include A16; include B16; end
module A18; include A17; include B17; end; module B18; include A17; include B17; end
module A19; include A18; include B18; end; module B19; include A18; include B18; end
module A20; include A19; include B19; end; module B20; include A19; include B19; end
module A21; include A20; include B20; end; module B21; include A20; include B20; end
module A22; include A21; include B21; end; module B22; include A21; include B21; end
module A23; include A22; include B22; end; module B23; include A22; include B22; end
module A24; include A23; include B23; end; module B24; include A23; include B23; end

# Second 24-level diamond without builtin modules (worst-case negative walk for
# Enumerable/Comparable checks, mixes_in_builtin_module, and tmc_includes).
module N0
  def n_tag; :n0; end
end

module M0
  def m_tag; :m0; end
end

module N1;  include N0;  include M0;  end; module M1;  include N0;  include M0;  end
module N2;  include N1;  include M1;  end; module M2;  include N1;  include M1;  end
module N3;  include N2;  include M2;  end; module M3;  include N2;  include M2;  end
module N4;  include N3;  include M3;  end; module M4;  include N3;  include M3;  end
module N5;  include N4;  include M4;  end; module M5;  include N4;  include M4;  end
module N6;  include N5;  include M5;  end; module M6;  include N5;  include M5;  end
module N7;  include N6;  include M6;  end; module M7;  include N6;  include M6;  end
module N8;  include N7;  include M7;  end; module M8;  include N7;  include M7;  end
module N9;  include N8;  include M8;  end; module M9;  include N8;  include M8;  end
module N10; include N9;  include M9;  end; module M10; include N9;  include M9;  end
module N11; include N10; include M10; end; module M11; include N10; include M10; end
module N12; include N11; include M11; end; module M12; include N11; include M11; end
module N13; include N12; include M12; end; module M13; include N12; include M12; end
module N14; include N13; include M13; end; module M14; include N13; include M13; end
module N15; include N14; include M14; end; module M15; include N14; include M14; end
module N16; include N15; include M15; end; module M16; include N15; include M15; end
module N17; include N16; include M16; end; module M17; include N16; include M16; end
module N18; include N17; include M17; end; module M18; include N17; include M17; end
module N19; include N18; include M18; end; module M19; include N18; include M18; end
module N20; include N19; include M19; end; module M20; include N19; include M19; end
module N21; include N20; include M20; end; module M21; include N20; include M20; end
module N22; include N21; include M21; end; module M22; include N21; include M21; end
module N23; include N22; include M22; end; module M23; include N22; include M22; end
module N24; include N23; include M23; end; module M24; include N23; include M23; end

class DiamondItem
  include A24
  extend N24

  attr_reader :val

  def initialize(val)
    @val = val
  end

  def each
    yield @val
    yield @val + 1
  end

  def <=>(other)
    @val <=> other.val
  end
end

class PlainDiamond
  include N24

  def deep_tag; :plain; end

  def method_missing(name, *args)
    :"mm_#{name}"
  end
end

class Float
  include N24
end

a = DiamondItem.new(3)
b = DiamondItem.new(5)
plain = PlainDiamond.new

# 1. is_a? and === (positive deep at depth 24 and negative exhaustive)
p [a.is_a?(A0), a.is_a?(B0), a.is_a?(A24), a.is_a?(Enumerable), a.is_a?(Comparable), a.is_a?(UnrelatedMod)]
p [A0 === a, B0 === a, A24 === a, UnrelatedMod === a]
p [DiamondItem.is_a?(N0), DiamondItem.is_a?(UnrelatedMod)]
p [plain.is_a?(N0), plain.is_a?(M0), plain.is_a?(UnrelatedMod)]

# 2. case/when over diamond modules (miss before hit)
def classify(x)
  case x
  when UnrelatedMod
    :unrelated
  when A0
    :a0
  when N0
    :n0
  else
    :other
  end
end
p [classify(a), classify(plain), classify(123)]

# 3. Comparable and Enumerable operations through 24-level diamond
p [a < b, b < a, a.between?(DiamondItem.new(1), b), a.map { |v| v * 10 }, a.select { |v| v.odd? }]
p [a.deep_tag, a.b_tag, plain.missing_ping]

# 4. method_defined? and instance_methods (positive, builtin, and negative)
p [
  DiamondItem.method_defined?(:deep_tag),
  DiamondItem.method_defined?(:map),
  DiamondItem.method_defined?(:between?),
  DiamondItem.method_defined?(:no_such_method_xyz),
  PlainDiamond.method_defined?(:n_tag),
  PlainDiamond.method_defined?(:no_such_method_xyz)
]
im = PlainDiamond.instance_methods(true)
p [im.include?(:n_tag), im.include?(:m_tag), im.include?(:deep_tag), im.include?(:no_such_method_xyz)]

# 5. Reopened builtin mixing in 24-level diamond (tmc_includes + mixes_in_builtin_module)
f = 1.5
p [f.is_a?(N0), f.is_a?(UnrelatedMod), f.n_tag, f.respond_to?(:n_tag), f.respond_to?(:no_such_method_xyz)]

# 6. Dynamic receiver across diamond-bearing classes
holder = ARGV.empty? ? DiamondItem : PlainDiamond
obj = ARGV.empty? ? a : plain
p [holder.method_defined?(:deep_tag), obj.deep_tag]
