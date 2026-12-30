# A flag set right before a break out of an #each that calls super, whose parent has an ensure: the optimized program
# read its value from before the loop.
class Closing
  def each
    [1, nil, 3].each { |x| yield x }
  ensure
    $closed = true
  end
end
class Plain < Closing
  def each = super
end
def full?(o)
  answer = true
  o.each { |x| unless x then answer = false; break end }
  answer
end
p full?(Plain.new)
