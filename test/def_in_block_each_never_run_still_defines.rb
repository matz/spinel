module G5
  def self.m(&b) = nil
  [1].each { m { def a10 = 1 } }
end
class H; include G5; end
p H.new.respond_to?(:a10)
