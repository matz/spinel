class StandardError
  def tag(a) = "se1-#{a}"
end
class RuntimeError
  def tag(*) = "RT:" + super
end
class StandardError
  def tag(a, b = :d) = "se2-#{a}-#{b}"
end
class StandardError
  def tag(a) = "se3" 
end
def go5 = puts(RuntimeError.new("t").tag(7))
go5
class StandardError
  def tag(a) = "se4-#{a}"
end
go5
