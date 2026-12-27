# A method_missing's send with its own block (`&blk`) hands it to the names
# some caller passes one with: a literal block, a `&` argument, a super that
# passes it on implicitly, and a method_missing that hands on a block of its
# own. Another name's method finds no block, as the call gave none.
class Target
  def plain(x) = [x, block_given?]
  def twice(x, &b) = b ? b.call(x) + b.call(x) : x
  def each
    return :no_block unless block_given?
    yield 1
    yield 2
    :done
  end
  def late(x, &b) = [x, b&.call]
  def shout(x) = block_given? ? yield(x) : x
  def wrapped(x) = block_given? ? yield(x) : "bare #{x}"
end
class Other
  def plain(x) = x
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk) = @t.public_send(name, *args, &blk)
  def respond_to_missing?(n, p = false) = true
end
class Loud < Fwd
  def method_missing(name, *args, &blk)
    return super(:shout, *args) if name == :yell
    super
  end
end
class Wrap < Fwd
  def method_missing(name, *args, &blk)
    super { |x| "wrapped #{x}" }
  end
end
targets = [Target.new, Other.new]
f = Fwd.new(targets[ARGV.size])
p f.plain(1)
p f.twice(2)
p f.twice(3) { |x| x * 10 }
p f.each
p(f.each { |x| p x })
pr = proc { :called }
p f.late(4)
p f.late(5, &pr)
p f.late(6, &nil)
l = Loud.new(targets[ARGV.size])
p l.yell("a")
p(l.yell("b") { |x| x.upcase })
p l.plain(7)
g = Fwd.new(Fwd.new(targets[ARGV.size]))
p(g.twice(8) { |x| x + 1 })
p g.plain(9)
