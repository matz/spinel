class Gen
  include Enumerable
  def each
    s = "a" * 1
    $keep = s
    yield s
  end
end
a = Gen.new.to_a
a.each { |s| s << "!" }
p a, $keep
