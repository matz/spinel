# A call of a method that self does not have, given a block by `&`, reaches method_missing with the block
class M
  def go(&b) = nope(1, &b)
  def method_missing(n, *a, &b) = [n, a, b&.call]
  def respond_to_missing?(*) = true
end
p M.new.go { 4 }, M.new.go

# beside a class without one
class N
  def go(&b) = nope(2, &b)
end
begin
  N.new.go { 1 }
rescue NoMethodError => e
  puts e.message
end
