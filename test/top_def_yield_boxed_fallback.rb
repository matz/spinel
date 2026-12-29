# A public top-level def that yields, reached as the fallback of a boxed
# receiver's dispatch: it runs with the call's block, or raises for none.
def ids(name)
  io = +""
  yield io
  "#{name}=" + io
end
public :ids

class Registry
  def self.ids = [1]
end

class Query
  def ids = [9]
end

def spread(o, args) = o.ids(*args)
def hand_on(o, args, &b) = o.ids(*args, &b)

p ids("a") { |io| io << "x" }
p spread(Registry, []), spread(Query.new, [])
begin
  spread(3, [1])
rescue LocalJumpError => e
  puts e.message
end
begin
  spread(3, [])
rescue ArgumentError => e
  puts e.message
end
p hand_on(Registry, []), hand_on(Query.new, [])
p hand_on(3, ["k"]) { |io| io << "z" }
