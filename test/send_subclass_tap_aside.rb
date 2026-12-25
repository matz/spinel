# where the program could tell a def above the override from Kernel's own, the
# call keeps Kernel's: method_defined?(:tap, false)
class Page
  def plain = self.then { 5 }
end
class Home < Page
  def tap = [:own, yield(9)]
  def then = :own
end

p Page.method_defined?(:tap, false)
p Page.new.plain, Home.new.plain
