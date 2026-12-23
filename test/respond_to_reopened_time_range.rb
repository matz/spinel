# respond_to? on a Time or Range asks the methods a program adds to the class.
class Time
  def stamp = :stamp
  def late = :late unless method_defined?(:late)
  def present = :mine unless method_defined?(:year)
  def hidden = :hidden
  private :hidden
end

class Range
  def span = :span
  def late = :late unless method_defined?(:late)
  def present = :mine unless method_defined?(:size)
  def hidden = :hidden
  private :hidden
end

t = Time.at(0)
p t.respond_to?(:stamp), t.respond_to?(:late), t.respond_to?(:present)
p t.respond_to?(:hidden), t.respond_to?(:hidden, true), t.respond_to?(:year), t.respond_to?(:nope)
p Time.method_defined?(:stamp), Time.method_defined?(:late), Time.method_defined?(:hidden)
p t.stamp, t.late

r = 1..3
p r.respond_to?(:span), r.respond_to?(:late), r.respond_to?(:present)
p r.respond_to?(:hidden), r.respond_to?(:hidden, true), r.respond_to?(:size), r.respond_to?(:nope)
p Range.method_defined?(:span), Range.method_defined?(:late), Range.method_defined?(:hidden)
p r.span, r.late

fr = 1.5..2.5
sr = "a".."c"
p fr.respond_to?(:span), sr.respond_to?(:span), fr.respond_to?(:nope)
