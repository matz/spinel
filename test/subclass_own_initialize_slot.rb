class Writer
  def initialize(out) = @out = out
  def add(s) = @out << s
end
class Plain < Writer
  def initialize(out)
    @out = out
  end
end
buf = String.new
Plain.new(buf).add("a")
puts buf
