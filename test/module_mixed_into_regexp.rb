# A module mixed into Regexp: its methods take a Regexp as self.
class Regexp
  def mine = source
end

module Hi
  def hi = "hi #{self.class} #{source} #{mine}"
  def both(text) = [match?(text), self =~ text, self === text, frozen?]
  def me = self
  def opt(n = 1, *rest, k: 2) = [n, rest, k]
  def with_block(&blk) = blk.call(source)
  def yields = yield([source, options])
  # Regexp's own methods come before an included module's
  def to_s = "Hi"
  def ===(other) = :hi
end

class Regexp
  include Hi
end

p /a/.hi
p /b/i.both("abc")
p /c/.me, /c/.me.source
p /d/.opt, /d/.opt(2, 3, k: 4)
p /e/.with_block { |s| s + "!" }
p /f/i.yields { |pair| pair }
p [/g/, /h/].map(&:hi)

mixed = [Regexp.new("i"), "s", nil][ARGV.size]
p mixed.hi, mixed.is_a?(Hi), mixed.respond_to?(:hi), Hi === mixed
p Regexp.include?(Hi), /j/.send(:hi), /k/.method(:hi).call
p /l/.to_s, /l/ === "l", mixed.to_s

module Extra
  def shout = source.upcase
end
class Regexp
  prepend Extra
end
p /m/.shout, mixed.shout
