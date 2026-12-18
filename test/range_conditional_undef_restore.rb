def go
  p (1..3).map { |x| x }
rescue NoMethodError => e
  p e.name
end
go
class Range
  undef each if ARGV.empty?
end
go
class Range
  def each = yield(88)
end
go
