# A program with its own block_given? keeps the added then as it was: a call
# with a block on the parent still yields.
class Page
  def block_given? = false
  def lit = self.then { 1 }
end
class Home < Page
  def then = :own
end

p Page.new.lit, Home.new.lit
p Page.new.send([:block_given?, :x][ARGV.size])
