class Sample
  def read(a, b, c)
    yield if block_given?
    [c, a, b]
  end
  alias fetch read
  def repeated(_a, _a, last) = [_a, last]
  def spread((a, b), c) = [c, a, b]
  def keyword(a, b:) = [b, a]
end
obj = Sample.new
2.times do
  p obj.read(1, 2, 3) { GC.start }
  p obj.fetch(1, 2, c: 3)
  p obj.repeated(1, 2, 3), obj.spread([1, 2], 3), obj.keyword(1, b: 2)
end
begin
  obj.read(1)
rescue ArgumentError => e
  p e.message
end
