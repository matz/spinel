# A receiverless clamp or between? of a Comparable class given a splat.
class Version
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def inspect = "v#{n}"
  def splat(*b) = clamp(*b)
  def splat_in?(*b) = between?(*b)
  def list(b) = clamp(*[b, b])
end

lo, mid, hi = Version.new(1), Version.new(3), Version.new(5)
p mid.splat(lo, hi), lo.splat(mid, hi), mid.splat_in?(lo, hi), hi.splat_in?(lo, mid)
p mid.list(lo), mid.list(hi)

begin
  mid.splat(lo, lo, lo)
rescue ArgumentError => e
  puts e.message
end
begin
  mid.splat_in?(lo)
rescue ArgumentError => e
  puts e.message
end
