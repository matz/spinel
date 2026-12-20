class Label
  attr_reader :left, :right

  def initialize
    @left = "old"
    @right = "new"
  end
  alias to_str left
end

def append(value)
  s = "x"
  s += [value, 1].first
  p s
end

label = Label.new
append(label)
class Label
  alias to_str right
end
append(label)
