class Parent
  def each_item(n)
    return enum_for(:each_item, n) unless block_given?
    n.times { |i| yield i }
  end
end
module Fast
  def each_item(n, extra) = :fast
end
class Child < Parent; end
Child.new.each_item(2) { |i| puts i }
p Child.new.each_item(3).to_a
class Child; include Fast; end
p Child.new.each_item(1, 2)
