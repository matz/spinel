# An UnboundMethod of a top-level def bound to a module, a class, a boolean or an object with a singleton method names
# the object's class, and no singleton class.
def who = self

def shown(m) = m.inspect.sub(/ [^ ]*:\d+>/, ">")

module Plain; end
module Own
  def self.x = 1
end
module Extended
  extend Comparable
end
class Kind; end

u = method(:who).unbind
puts shown(u.bind(Plain)), shown(u.bind(Own)), shown(u.bind(Extended)), shown(u.bind(Kind))
puts shown(u.bind(Comparable)), shown(u.bind(String)), shown(u.bind(Process))
yes = ARGV.empty?
held = u.bind(yes)
GC.start
puts shown(held), shown(u.bind(!yes)), shown(held.unbind)
p held.call, u.bind(!yes).receiver

t = Object.new
def t.x = 1
puts shown(u.bind(t)), shown(u.bind(7))
p u.bind(t).call.equal?(t)
