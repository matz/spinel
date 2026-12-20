class Range
  if ARGV.length > 1
    def each
      yield 42
    end
  end
  if ARGV.length > 2
    def each
      yield 43
    end
  end
end
p (1..3).entries
class Range
  def each
    yield 55
  end
end
p (1..3).entries
