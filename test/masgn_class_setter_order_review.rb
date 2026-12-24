$g = :old
class K
  def self.a=(v); puts "setter sees $g=#{$g.inspect}"; end
end
K.a, $g = 1, :new
p $g
class O; def b=(v); puts "o.b"; end; end
class J; def self.a=(v); puts "K.a"; end; end
o = O.new
J.a, o.b = 1, 2
