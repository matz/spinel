# Each override is reachable. Lookup by exception class name must include
# the last definition, its descendants and reopened builtin exceptions.
class E1 < StandardError; def self.name = "override1"; end
class E2 < StandardError; def self.name = "override2"; end
class E3 < StandardError; def self.name = "override3"; end
class E4 < StandardError; def self.name = "override4"; end
class E5 < StandardError; def self.name = "override5"; end
class E6 < StandardError; def self.name = "override6"; end
class E7 < StandardError; def self.name = "override7"; end
class E8 < StandardError; def self.name = "override8"; end
class E9 < StandardError; def self.name = "override9"; end
class E10 < StandardError; def self.name = "override10"; end
class E11 < StandardError; def self.name = "override11"; end
class E12 < StandardError; def self.name = "override12"; end
class E13 < StandardError; def self.name = "override13"; end
class E14 < StandardError; def self.name = "override14"; end
class E15 < StandardError; def self.name = "override15"; end
class E16 < StandardError; def self.name = "override16"; end
class E17 < StandardError; def self.name = "override17"; end
class E18 < StandardError; def self.name = "override18"; end
class E19 < StandardError; def self.name = "override19"; end
class E20 < StandardError; def self.name = "override20"; end
class E21 < StandardError; def self.name = "override21"; end
class E22 < StandardError; def self.name = "override22"; end
class E23 < StandardError; def self.name = "override23"; end
class E24 < StandardError; def self.name = "override24"; end
class E25 < StandardError; def self.name = "override25"; end
class E26 < StandardError; def self.name = "override26"; end
class E27 < StandardError; def self.name = "override27"; end
class E28 < StandardError; def self.name = "override28"; end
class E29 < StandardError; def self.name = "override29"; end
class E30 < StandardError; def self.name = "override30"; end
class E31 < StandardError; def self.name = "override31"; end
class E32 < StandardError; def self.name = "override32"; end
class E33 < StandardError; def self.name = "override33"; end
class Child < E33; end
class RuntimeError; def self.name = "reopened"; end

p [E1, E2, E3, E4, E5, E6, E7, E8,
   E9, E10, E11, E12, E13, E14, E15, E16,
   E17, E18, E19, E20, E21, E22, E23, E24,
   E25, E26, E27, E28, E29, E30, E31, E32,
   E33].size
p (raise E1 rescue $!).class.name
p (raise E32 rescue $!).class.name
p (raise E33 rescue $!).class.name
p (raise Child rescue $!).class.name
p (raise "failure" rescue $!).class.name
p (raise TypeError rescue $!).class.name
