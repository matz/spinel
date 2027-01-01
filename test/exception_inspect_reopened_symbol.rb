class Exception
  def inspect = :x
end

class ESub < StandardError; end

def rep(e)
  p e.inspect, e.send(:inspect), e.public_send(:inspect), e.method(:inspect).call
  p e, [e], [e].map(&:inspect)
  s = e.inspect
  p s.class, s.to_s + "!"
end

rep(ESub.new("m"))
rep(ESub.new("q").freeze)
begin
  Integer("z")
rescue => e
  rep(e)
end
typed = ESub.new("t")
p typed.inspect
