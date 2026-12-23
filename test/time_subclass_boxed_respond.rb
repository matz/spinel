# A boxed object of a Time subclass responds to Time's methods.
class Stamp < Time
  def extra = 1
  private def hidden = 2
end
def r(x, n) = p(x.respond_to?(n))
[Time.at(1), Stamp.at(1), nil, "a", [1]].each do |v|
  r(v, :year)
  r(v, :extra)
  p v.respond_to?(:hidden, true)
end
