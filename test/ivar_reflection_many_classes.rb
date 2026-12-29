# instance_variable_get, _set, _defined? and instance_variables with a name the run makes, on receivers of many classes:
# two sites of each share one function over the classes, and answer as each site's own switch does
class K0
  attr_accessor :b0
  def initialize; @a0 = 0; @s0 = "s0"; @f0 = 0.5; end
end
class K1
  attr_accessor :b1
  def initialize; @a1 = 1; @s1 = "s1"; @f1 = 1.5; end
end
class K2
  attr_accessor :b2
  def initialize; @a2 = 2; @s2 = "s2"; @f2 = 2.5; end
end
class K3
  attr_accessor :b3
  def initialize; @a3 = 3; @s3 = "s3"; @f3 = 3.5; end
end
class K4 < K3
  attr_accessor :b4
  def initialize; super; @a4 = 4; @s4 = "s4"; @f4 = 4.5; end
end
class K5
  attr_accessor :b5
  def initialize; @a5 = 5; @s5 = "s5"; @f5 = 5.5; end
end
class K6
  attr_accessor :b6
  def initialize; @a6 = 6; @s6 = "s6"; @f6 = 6.5; end
end
class K7
  attr_accessor :b7
  def initialize; @a7 = 7; @s7 = "s7"; @f7 = 7.5; end
end
class K8
  attr_accessor :b8
  def initialize; @a8 = 8; @s8 = "s8"; @f8 = 8.5; end
end
class K9 < K8
  attr_accessor :b9
  def initialize; super; @a9 = 9; @s9 = "s9"; @f9 = 9.5; end
end
class K10
  attr_accessor :b10
  def initialize; @a10 = 10; @s10 = "s10"; @f10 = 10.5; end
end
class K11
  attr_accessor :b11
  def initialize; @a11 = 11; @s11 = "s11"; @f11 = 11.5; end
end
class K12
  attr_accessor :b12
  def initialize; @a12 = 12; @s12 = "s12"; @f12 = 12.5; end
end
class K13
  attr_accessor :b13
  def initialize; @a13 = 13; @s13 = "s13"; @f13 = 13.5; end
end
class K14 < K13
  attr_accessor :b14
  def initialize; super; @a14 = 14; @s14 = "s14"; @f14 = 14.5; end
end
class K15
  attr_accessor :b15
  def initialize; @a15 = 15; @s15 = "s15"; @f15 = 15.5; end
end
class K16
  attr_accessor :b16
  def initialize; @a16 = 16; @s16 = "s16"; @f16 = 16.5; end
end
class K17
  attr_accessor :b17
  def initialize; @a17 = 17; @s17 = "s17"; @f17 = 17.5; end
end
class K18
  attr_accessor :b18
  def initialize; @a18 = 18; @s18 = "s18"; @f18 = 18.5; end
end
class K19 < K18
  attr_accessor :b19
  def initialize; super; @a19 = 19; @s19 = "s19"; @f19 = 19.5; end
end
class K20
  attr_accessor :b20
  def initialize; @a20 = 20; @s20 = "s20"; @f20 = 20.5; end
end
class K21
  attr_accessor :b21
  def initialize; @a21 = 21; @s21 = "s21"; @f21 = 21.5; end
end
class K22
  attr_accessor :b22
  def initialize; @a22 = 22; @s22 = "s22"; @f22 = 22.5; end
end
class K23
  attr_accessor :b23
  def initialize; @a23 = 23; @s23 = "s23"; @f23 = 23.5; end
end
class K24 < K23
  attr_accessor :b24
  def initialize; super; @a24 = 24; @s24 = "s24"; @f24 = 24.5; end
end
class K25
  attr_accessor :b25
  def initialize; @a25 = 25; @s25 = "s25"; @f25 = 25.5; end
end
class K26
  attr_accessor :b26
  def initialize; @a26 = 26; @s26 = "s26"; @f26 = 26.5; end
end
class K27
  attr_accessor :b27
  def initialize; @a27 = 27; @s27 = "s27"; @f27 = 27.5; end
end
class K28
  attr_accessor :b28
  def initialize; @a28 = 28; @s28 = "s28"; @f28 = 28.5; end
end
class K29 < K28
  attr_accessor :b29
  def initialize; super; @a29 = 29; @s29 = "s29"; @f29 = 29.5; end
end
ALL = [K0.new, K1.new, K2.new, K3.new, K4.new, K5.new, K6.new, K7.new, K8.new, K9.new, K10.new, K11.new, K12.new, K13.new, K14.new, K15.new, K16.new, K17.new, K18.new, K19.new, K20.new, K21.new, K22.new, K23.new, K24.new, K25.new, K26.new, K27.new, K28.new, K29.new]
class Items < Array; def initialize(*a) = (super; @tag = 1); end
class Oops < StandardError; def initialize(m = "e") = (super; @code = 4); end
Pair = Struct.new(:x, :y) do def initialize(*a) = (super; @z = 9) end
Fixed = Data.define(:x)
class Meta; @lvl = 5; class << self; attr_accessor :lvl; end; end
class Any; def initialize = @q = 1; def method_missing(n, *a) = [:missing, n]; def respond_to_missing?(n, all = false) = true; end
def name(s) = s.downcase.to_sym
def try
  yield
rescue NameError, FrozenError, TypeError => e
  [e.class, e.message.gsub(/0x\h+/, "0x")]
end
NAMES = %w[@A0 @S1 @F2 @A4 @TAG @CODE @Z @Q @LVL @NEW @X].map { |s| name(s) }
def by_symbol(o)
  p NAMES.map { |n| try { o.instance_variable_get(n) } }, NAMES.map { |n| try { o.instance_variable_defined?(n) } }
  p try { o.instance_variables }
  p try { o.instance_variable_set(name("@NEW"), 7) }, try { o.instance_variable_set(name("@A0"), "w") }
  p try { o.instance_variable_get(name("BAD")) }, try { o.instance_variable_set(name("NO"), 1) }, try { o.instance_variable_defined?(3) }
end
def by_string(o)
  p NAMES.map { |n| try { o.instance_variable_get(n.to_s) } }, NAMES.map { |n| try { o.instance_variable_defined?(n.to_s) } }
  p try { o.instance_variables.size }
  p try { o.instance_variable_set("@NEW".downcase, nil) }, try { o.instance_variable_set("@F2".downcase, 2.5) }, try { o.instance_variables.sort }
end
list = [K0.new, K1.new, K2.new, K4.new, K0.new.freeze, Items.new([1]), Oops.new, Pair.new(1, 2), Fixed.new(x: 1), Any.new, Meta, K0, Object.new, self, 3, nil, :s, "str", 2.5, [1]]
list.each { |o| by_symbol(o); by_string(o) }
ALL.each_with_index { |o, i| p [o.instance_variables, o.instance_variable_get(name("@S#{i}")), o.instance_variable_defined?(name("@B#{i}"))] }
