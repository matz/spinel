# a constant the class has by a path write, a block of its body, or the top
# level for const_get is no miss for const_missing
module Other; def self.const_missing(n) = "other #{n}"; end
class Base; def self.k = self::X; end
class Own < Base; X = :own; end

class K
  def self.const_missing(n) = "missing #{n}"
  def self.x = self::Limit
  %w[a].each { |s| W = s }
  def w = self.class::W
end
K::Limit = 10

Y = :top
module Mo
  def self.const_missing(n) = "missing #{n}"
  def self.a(go) = go ? self::Y : nil
  def self.b = const_get(:Y)
end

module Un; def self.const_missing(n) = "un #{n}"; end
module Mi; def y = self.class::Y; end
class B; include Mi; end

begin
  p Base.k
rescue NameError => e
  puts e.message
end
p Own.k, K.x, K.new.w
p Mo.a(false), Mo.b
begin
  p B.new.y
rescue NameError => e
  puts e.message
end
