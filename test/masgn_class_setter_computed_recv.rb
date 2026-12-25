$g = :old
class K
  def self.a=(v); puts "K.a=#{v.inspect} g=#{$g.inspect}"; end
end
class O; def x=(v); puts "O.x=#{v} g=#{$g}"; end; end
def o; puts "o"; $g = :o; O.new; end
K.a, o.x = 1, 2
