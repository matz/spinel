# A def of a Comparable method's name that the class body may not run: where it has not run, a call reaches
# Comparable's method.
class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(V) ? v <=> o.v : nil
  ARGV.each { def ==(o) = :own }
  ARGV.each { def <(o) = :own }
  ARGV.each { def >=(o) = :own }
  ARGV.each { def clamp(*) = :own }
  ARGV.each { def between?(*) = :own }
end
p V.new(1) == V.new(1), V.new(1) == V.new(2), V.new(1) == 3
p V.new(1) < V.new(2), V.new(2) < V.new(1), V.new(2) >= V.new(2)
begin
  V.new(1) < 3
rescue ArgumentError => e
  p e.message
end
begin
  V.new(1) >= nil
rescue ArgumentError => e
  p e.message
end
p V.new(9).clamp(V.new(1), V.new(3)).v, V.new(0).clamp(V.new(1)..V.new(3)).v
p V.new(2).between?(V.new(1), V.new(3))

class S
  include Comparable
  def <=>(o) = 0
  if ARGV.size > 3
    def between?(a, b) = :own
  end
end
p S.new.between?(1, 2)
