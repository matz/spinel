# the methods of a module included in Object, on a value of a builtin class
module Tryable
  def try(*args) = public_send(*args)
  def zz = "zz of #{self.class}"
  def yy = yield(self)
  def inspect = "never for an Integer"
  def size = -1
  def hidden = 1
  private :hidden
end
module Deeper
  def deep = "deep"
end
Tryable.include(Deeper)
class Object
  include Tryable
end
def t; p yield; rescue NoMethodError => e; puts e.message; end
[1, "s", :s, nil, true, 1.5, [1], {a: 1}, (1..2), Integer, Comparable, Object.new.class].each do |v|
  t { [v.zz, v.try(:nil?), v.deep, v.yy { 2 }] }
end
t { 1.try(:frozen?) }
t { [1.respond_to?(:zz), "s".respond_to?(:deep), 1.respond_to?(:hidden)] }
t { [1, "ab", [1]].map { |v| [v.size, v.inspect] } }
t { 1.hidden }
t { 1.send(:hidden) }
t { [1, 2].map(&:zz) }
t { zz }
module Later; def later = "later"; end
t { 1.later }
Object.include(Later)
t { 1.later }
module Pre; def zz = "pre"; end
Object.prepend(Pre)
t { 1.zz }
