class Range
  def each
    yield 9
  end
end
begin
  p (1..3).count(begin
    if ARGV.empty?
      class Range
        undef each
      end
    end
    9
  end)
rescue NoMethodError => e
  p e.name
end
