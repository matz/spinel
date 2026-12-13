# A != captured by an alias asks the reopened == alone with a nil operand, beside a program class whose == answers for nil.
class Other
  def ==(o) = o.nil? ? :other_eq : true
end
class Range
  alias ne_without !=
  def ==(o)
    return false if o.nil?
    [ne_without(nil), self.ne_without(nil), (ne_without(nil) ? 1 : 2)]
  end
  def !=(o)
    puts "reopened !="
    true
  end
  def via(o) = ne_without(o)
end
xs = [(1.0..2.0), 0, Other.new]
p(xs[0] == (1.0..2.0))
p(xs[0] == nil)
p(xs[0] != nil)
p(xs[0].via(nil))
p(xs[2] != nil)
p(xs[2] == nil)
