module Big
  def ===(o) = o.is_a?(Integer) && o > 5
end
class Lim; include Big; end
pats = [Lim.new, 1..2]
[1, 9].each { |v| pats.each { |pt| case v when pt then p [v, :hit] end } }
