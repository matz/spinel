# A class header whose namespace is a constant holding a value the compiler
# does not resolve to a class or module, beside a top-level class of the same
# leaf: the header's class went by the leaf alone and reopened the top-level
# one, so Leaf.who answered "widget" where CRuby answers "top". Such a
# program is refused at the header.
class Leaf
  def self.who = "top"
end
module Widget; end
a = [Widget]
a = nil if ARGV.size > 99
Holder = a.first
class Holder::Leaf
  def self.who = "widget"
end
p Leaf.who
