# An exception's to_str matters to String#== alone: every other builtin value
# compares with it as with any exception.
class Conv < StandardError
  def to_str = "a"
  def ==(o) = o == 1 || o == 1.5
end
begin
  raise Conv
rescue => v
  p 1 == v, 2 == v, 1 != v, 1.5 === v, 1r == v, :a == v, true == v, nil == v
  case v
  when 3, :a then p :no
  when 1.5 then p :float
  end
end
