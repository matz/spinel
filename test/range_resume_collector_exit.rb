def consume(e)
  p e.each { |x| p x; break :stop }
  begin
    e.each { raise "consumer" }
  rescue RuntimeError => error
    p error.message
  end
end

e = (1..3).group_by
class Range
  def each
    yield 11
    p :late
    yield 22
  ensure
    p :finish
  end
end
consume(e)
