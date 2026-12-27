module Shop
  ARGV.each { include Helpers }
  EXTRA = :extra
end
class Other
  def self.e = defined?(EXTRA).inspect
  def self.r = (EXTRA rescue $!.class)
end
p Other.e, Other.r
p Shop::EXTRA

ARGV.each { include Missing }
module Deep
  INNER = 1
end
p((INNER rescue $!.class))
p defined?(INNER)
