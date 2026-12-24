class Integer
  def step(*a)
    yield :mine
    self
  end
end
1.step(3, 1r/2) { |x| p x }
