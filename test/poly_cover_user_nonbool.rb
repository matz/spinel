class Window
  def cover?(x) = :win
end
vals = [1..10, Window.new]
p vals.map { |v| v.cover?(2) }
p vals.map { |v| v.cover?(20) }
