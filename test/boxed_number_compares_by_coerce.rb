# spinel: int64
# A number held beside other values answers what the coerced pair's operator does.
class Scale
  def <(o) = "less than #{o.class}"
  def >(o) = [:more]
  def <=(o) = :at_most
  def >=(o) = 7
end
class Mark
  def coerce(o) = [Scale.new, self]
end
class Own
  def <(o) = "own"
  def coerce(o) = [Scale.new, self]
end
def less(a, b) = a < b
[3, 2.5, "x"].first(2).each do |r|
  p r < Mark.new, r > Mark.new, r <= Mark.new, r >= Mark.new
  puts "true" if r < Mark.new
  p !(r < Mark.new), (r < Mark.new || 1)
end
[3, 2.5, 2**70, Own.new].each { |r| p r < Own.new }
p less(3, Mark.new), less(2.5, Mark.new), less(3, 4), less("a", "b")
x = [3, "x"][0] >= Mark.new
p x
p [3, "x"][0].send(:<=, Mark.new)
p [1, 5, "x"].first(2).select { |r| r < Mark.new }, [1, 2.5, 7].map { |r| r < 5 }
# ...beside a class whose own operator answers true or false
class Plain
  def >=(o) = true
end
class Quiet
  def coerce(o) = [1.5, 2]
  def >=(o) = nil
end
[3, 2.5, Plain.new].each { |r| p r >= Quiet.new }
[3, Plain.new].each { |r| p r >= Mark.new }
