# A String a Thread or a Fiber is handed through an optional block parameter
# is the caller's: the block's in-place change reaches it, from a global, an
# ivar, a class variable or self.
$g = +"g"
Thread.new($g) { |x = nil| x << "!" }.join
p $g
@i = +"i"
f = Fiber.new { |x = nil| x << "?" }
f.resume(@i)
p @i
class K
  @@c = +"c"
  def self.go = Thread.start(@@c) { |x = nil| x.upcase! }.join
  def self.c = @@c
end
K.go
p K.c
class String
  def twice = Thread.new(self) { |x = nil| x << x }.join
end
s = +"ab"
s.twice
p s
