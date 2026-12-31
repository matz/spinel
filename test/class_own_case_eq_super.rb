# A class's own `===` whose super takes the arguments through a rest parameter, a default or a block parameter runs for
# `K === v`, a when, a rescue and grep, and its super is Module's test.
$hit = nil
class K1
  def self.===(*a)
    $hit = 1
    super
  end
end
p((K1 === 3), $hit)
$hit = nil
class K2
  def self.===(*a, &b)
    $hit = 1
    super
  end
end
p((K2 === 3), $hit)
$hit = nil
class K3
  def self.===(a = 1)
    $hit = 1
    super
  end
end
p((K3 === 3), $hit)
$hit = nil
class K4
  def self.===(*a)
    $hit = 1
    super
  end
end
p K4.===(3), $hit
p K4 === 3
$hit = nil
class K5
  def self.===(*a, &b)
    $hit = 1
    super
  end
end
p K5 === 3, $hit
case 3
when K5 then 1
end
$hit = nil
class K6; end
class L6 < K6
  def self.===(*a)
    $hit = 1
    super
  end
end
p((L6 === 3), (L6 === L6.new), $hit)
x = [K6, L6]
p x.map { |k| k === L6.new }
case L6.new
when L6 then p :l
end
$hit = nil
module T7
  def ===(*a)
    $hit = 1
    super
  end
end
class K7; extend T7; end
p((K7 === 3), $hit)
case K7.new
when K7 then p :k
end
$hit = nil
class K8
  def self.===(o) = super ? :yes : nil
end
p((K8 === K8.new), (K8 === 3))
p [K8, String].map { |k| k === K8.new }
case K8.new
when K8 then p :k
end
$hit = nil
class K9
  def self.===(*a, &b) = $hit = super
end
begin
  raise "x"
rescue K9
rescue => e
  p $hit
end
p [K9.new, 3].grep(K9).size
class K10
  def self.===(o, *r) = r.empty? && super(o)
end
class M10 < K10
  def self.===(o) = o == 5 || super
end
p K10 === K10.new, M10 === 5, M10 === 6, M10 === M10.new, K10 === M10.new
