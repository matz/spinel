class String
  def each_line
    yield self
  end
end
class Inflated
  def initialize(data) = @data = data
  def each_line
    @data.each_line { |l| yield l }
    p @data
  end
end
out = []
mark = proc { |s| s << "*"; out << s }
Inflated.new(+"x").each_line(&mark)
p out
