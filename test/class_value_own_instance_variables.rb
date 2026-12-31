# A class held in a variable lists its own instance variables where another class defines
# self.instance_variables.
class C
  @a = 1
  def self.instance_variables = [:own]
end
class E
  @a = 1
  @b = 2
end
class F < C; @z = 1; end
module M; @m = 1; end
class O; def initialize = @o = 1; end
def f(k) = k.instance_variables
p f(C), f(E), f(F), f(M), f(String)
[C, E, F, M].each { |k| p k.instance_variables }
x = [C, O.new, E, 3][ARGV.size]
p x.instance_variables
[C, O.new, E, 3].each { |k| p k.instance_variables }
p [C, E].map(&:instance_variables)
