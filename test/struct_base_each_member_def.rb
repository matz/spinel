S = Struct.new(:a, :b) do
  def a = 7
  def each
    return to_enum(:each) unless block_given?
    yield a
    yield b
    self
  end
end
s = S.new(1, 2)
s.each_with_index { |v, i| p [v, i] }
p s.map { |v| v }
