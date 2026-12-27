# clamp of a Comparable object by a Range a variable holds: of the program's
# objects, of numbers or Strings, or boxed.
class Version
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> (o.is_a?(Version) ? o.n : o)
  def inspect = "v#{n}"
  def in_range(r) = clamp(r)
end

def objects(v, r) = v.clamp(r)
def floats(v, r) = v.clamp(r)
def strings(v, r) = v.clamp(r)
def boxed(v, r) = v.clamp(r)

lo, mid, hi = Version.new(1), Version.new(3), Version.new(5)
p objects(hi, lo..mid), objects(lo, mid..hi), objects(mid, lo..hi)
p hi.in_range(lo..mid), lo.in_range(mid..), hi.in_range(..mid)
p floats(hi, 1.0..2.5), floats(mid, 1.0..9.5), hi.clamp(6.5..)
p strings(Version.new("m"), "a".."c"), strings(Version.new("b"), "a".."c")
[lo..mid, 1..3, 7.., "x"].each do |r|
  p boxed(hi, r)
rescue TypeError => e
  puts e.message
end
begin
  objects(mid, lo...hi)
rescue ArgumentError => e
  puts e.message
end
