module Formula
  def self.value(src) = eval(src)
end
raise unless {a: 1, b: 2}.first(1) == [[:a, 1]]
