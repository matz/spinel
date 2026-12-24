class Gen
  include Enumerable
  def each
    s = "a" * 1
    yield s
    yield s
  end
end
a = Gen.new.to_a
a[0] << "!"
p a
