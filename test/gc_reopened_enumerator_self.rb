# a method added to Enumerator keeps the temporary it is called on alive
class Enumerator
  def nx
    a = []
    200.times { |i| a << "s#{i}" * 50 }
    [self.next, a.size]
  end
  def first_next = [self.next]
end
p [1, 2].each.nx
p [3, 4].each.first_next
p %w[a b].each_with_index.first_next
