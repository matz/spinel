class Range
  if ARGV.length > 0
    def each
      yield 7
    end
  end
  if ARGV.length > 1
    def each
      yield 9
    end
  end
end
p (1..3).entries
p (1..3).map { |x| x + 1 }
