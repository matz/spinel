# Method#receiver of a Method taken on a call's value answers the object the
# Method holds, evaluated once.
def make(log)
  log << :made
  [3, 1]
end

m = Hash.new.method(:store)
m.call(:a, 1)
p m.receiver
m.call("b", nil)
p m.receiver, m.receiver.size

m = String.new("ab").method(:concat)
m.call("c")
p m.receiver

counts = Hash.new(0).method(:[])
p counts.call(:a)
p counts.receiver

log = []
m = make(log).method(:push)
m.call(2)
p m.receiver
p m.receiver.sort
p m.receiver.equal?(m.receiver)
p log

n = 5
m = "n#{n}".method(:<<)
m.call("!")
p m.receiver

m = (n + 1).method(:+)
p m.call(2), m.receiver
m = n.to_s.method(:size)
p m.call, m.receiver
m = "k".to_sym.method(:to_s)
p m.call, m.receiver
m = (n > 3).method(:to_s)
p m.call, m.receiver
m = [1, "a", nil].last.method(:to_a)
p m.call, m.receiver
m = [4, "a"].first.method(:to_s)
p m.call, m.receiver
m = ([7, 8]).method(:pop)
p m.call, m.receiver
m = [1.5, 2.5].map { |f| f * 2 }.method(:shift)
p m.call, m.receiver
m = { a: 1 }.merge({ b: 2 }).method(:delete)
p m.call(:a), m.receiver
m = %w[x y].map(&:upcase).method(:pop)
p m.call, m.receiver
