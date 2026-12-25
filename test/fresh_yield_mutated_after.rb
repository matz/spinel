class Gen
  include Enumerable
  def each
    s = "a" * 1
    yield s
    s << "?"
  end
end
a = Gen.new.to_a
p a
a.each { |s| s << "!" }
p a
