def walk
  (1..3).each { |x| p x }
rescue NoMethodError => e
  p e.name
end
walk
class Range
  undef each
end
walk
class Range
  if ARGV.empty?
    def each = yield(34)
  end
end
walk
