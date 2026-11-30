# On a subclass of Set, |, &, -, ^, +, flatten, classify's groups and
# divide's groups are instances of the subclass, as in CRuby.
require "set"
class Tags < Set
  def tagged = map { |x| "##{x}" }
end
t = Tags[1, 2]
p (t | [3]).class
p (t & [1]).class
p (t - [1]).class
p (t ^ [1]).class
p (t + [4]).class
p t.flatten.class
p t.classify(&:odd?)[true].class
d = t.divide(&:odd?)
p d.class, d.map(&:class)
p (t | [3]).tagged
s = Set[1, 2]
p (s | [3]).class, (s & [1]).class, s.flatten.class
