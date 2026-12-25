# A method the program adds to String runs with an instance of a subclass
# as self: a call on self, by send or from a block finds the subclass's
# method, and self handed on keeps the subclass's methods.
class String
  def suffix = "!"
  def shout = upcase + suffix
  def via_send = send(:suffix)
  def in_block = [1].map { suffix }.first
  def bang! = (upcase!; self)
  def add(x) = (self << x; self)
  def twice = self * 2
  def len2 = length * 2
  def first_ch = self[0]
  def same?(o) = self == o
  def wrapped = Wrap.new(self)
  def me = self
end

class Loud < String
  def initialize(s, n = 3)
    super(s)
    @n = n
  end
  def suffix = "!" * @n
  def loud? = true
end

class Wrap
  def initialize(s) = @s = s
  def loud? = @s.respond_to?(:loud?)
  def suffix = @s.suffix
end

l = Loud.new("ab")
p l.shout, l.via_send, l.in_block, l.twice, l.len2, l.first_ch, l.same?("ab")
p l.wrapped.loud?, l.wrapped.suffix, "x".wrapped.loud?, "x".wrapped.suffix
m = l.me
p m.suffix, m.respond_to?(:loud?), m.class
p l.add("c"), l.class
p l.bang!, l.class
s = +"hi"
p s.shout, s.add("!"), s.bang!, s.twice, s.len2, s.first_ch
p "q".shout, "q".via_send, "q".in_block
