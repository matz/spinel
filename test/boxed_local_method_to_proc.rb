# `x.to_proc` of a local that holds a Method, read from a Hash entry, where
# another Hash holds a Symbol under the key: the Method's own Proc.
class Sink
  def give(pr) = [1, 2].map(&pr)
  def two = yield(3)
end

OTHER = { k: :upcase }
h = { k: 2.method(:+) }
x = h[:k]
p x.to_proc.call(3), x.to_proc[3], x.to_proc.yield(3), x.to_proc === 3
p (x.to_proc >> ->(y) { [y] }).call(3)
p (x.to_proc << ->(y) { y * 10 }).call(3)
p x.to_proc.curry.call(3), x.to_proc.arity, x.to_proc.lambda?
p Sink.new.give(x.to_proc), Sink.new.two(&x.to_proc)
p OTHER[:k].to_proc.call("z")
