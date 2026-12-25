# Keywords given to `store` on a receiver that may be a Hash: the Hash keeps
# them as one Hash, and a class's own `store` takes them as its last argument.
class Service
  def store(status, row) = p([status, row])
end

def tell(word)
  puts word
  word
end

table = {}
[Service.new, table].each { |thing| thing.store(tell("k"), scope: tell("x"), who: "me") }
p table
things = [Service.new, {}]
things.first.store(201, scope: "x")
p things.last.store(:a, b: 1)
p things.last.store("last", 5)
p things.last
