# spinel: gc-stress
class Source
  def initialize = @items = [1]
  def to_ary = Fiber.yield(@items)
end

f = Fiber.new { [0].concat(Source.new) }
p f.resume

class Source
  undef_method :to_ary
end

begin
  f.resume(nil)
rescue TypeError => e
  puts e.message
end
