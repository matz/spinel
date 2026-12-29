# Nested send(:send, name) with a computed target name and no block returns
# Kernel's Enumerator for then and yield_self while subclass overrides keep
# their own behavior.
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
  p page.send(:send, name).class
  p Page.new.public_send(:public_send, name).class
  p Page.new.send(:__send__, name).class
  p Page.new.send(:send, :public_send, name).class
end
e = page.send(:send, [:then, :n][ARGV.size])
p e.size, e.first.class
p Page.new.lit + 1, Page.new.str + "t"
p Home.new.lit, Home.new.str
p Home.new.send(:send, [:then, :n][ARGV.size])
