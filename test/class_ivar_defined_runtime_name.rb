# instance_variable_defined? with a name the run makes, on a class or module whose class-level instance variables have slots
class Meta; @lvl = 5; class << self; attr_accessor :lvl, :other; end; end
class M2; @lvl = "a"; def self.fill = @late = 1; end
module Mo; @lvl = "s"; end
class M3 < Meta; end
def nm(s) = s.downcase.to_sym
def q(o) = %w[@LVL @OTHER @LATE @ZED].map { |s| o.instance_variable_defined?(nm(s)) }
[Meta, M2, Mo, M3, String, Object.new, 3].each { |o| p q(o) }
M2.fill
Meta.other = 2
M3.lvl = 1
[Meta, M2, Mo, M3].each { |o| p q(o), o.instance_variable_defined?("@LATE".downcase) }
