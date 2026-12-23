# A computed send on a receiver of one of two classes, with a block that reads its parameter: the builtins' arms
# use the block's parameter beside arms that declare it for themselves.
class A
  def go = yield(1)
end
class B
  def go = yield(2)
end
o = [B.new, A.new].first
name = %w[g o].join
p o.send(name) { |x| x }
p o.send(name) { |x| 3 }
p [B.new, A.new].last.public_send(%w[g o].join) { |x| x * 10 }
def f(o, n) = o.__send__(n) { |x| [x] }
p f([B.new, A.new].first, name), f([B.new, A.new].last, name)
