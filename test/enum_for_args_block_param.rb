# enum_for with arguments after the name, of a method that takes &b
# instead of yielding: the arguments reach the method, and the Enumerator
# hands it the block.
class Walker
  def each_in(list, &b)
    list.each { |x| b.call(x) }
  end
  def each_scaled(list, k, &blk)
    list.each { |x| blk.(x * k) }
    :done
  end
  def each_ancestor(list, &block)
    return enum_for :each_ancestor, list unless block
    list.each(&block)
  end
  def ancestors_of(list) = enum_for :each_ancestor, list
  def all = enum_for(:each_in, [1, 2]).to_a
  def scaled(k) = to_enum(:each_scaled, [1, 2, 3], k)
end

w = Walker.new
p w.all
p w.enum_for(:each_in, %w[a b c]).to_a
e = w.scaled(10)
p e.to_a
p e.next, e.next, e.next
begin
  e.next
rescue StopIteration
  p :stop
end
p e.map { |x| x + 1 }
e2 = w.scaled(2)
p(e2.each { |x| print x, " " })
p w.scaled(3).size
p w.ancestors_of([:a, :b]).to_a
p w.each_ancestor([3, 4]).map { |x| x * 2 }
w.each_ancestor([5, 6]) { |x| print x, " " }
puts
