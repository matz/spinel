class Range
  def ==(o) = true
end
xs = [(Time.at(1)..Time.at(3)), 0]
p(xs[0] == nil)
