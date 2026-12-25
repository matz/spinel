# A send of a run-time name reaches then or yield_self with no block, and gets
# Kernel's Enumerator; a subclass's own method still runs from the parent.
class Page
  def initialize = @n = 2
  attr_reader :n
  def lit = self.then { |x| x.n + 1 }
  def str = self.yield_self { "s" }
end
class Home < Page
  def then = :own
  def yield_self = :mine
end

page = [Page.new, 1][ARGV.size]
%i[then yield_self n].each do |name|
  p page.public_send(name).class
  p Page.new.send(name).class
end
e = page.send([:then, :n][ARGV.size])
p e.size, e.first.class
p Page.new.lit + 1, Page.new.str + "t"
p Home.new.lit, Home.new.str
p Home.new.send([:then, :n][ARGV.size])
