# v.at(i) on a value that may be an object with its own at, an Array or a
# String, where a class of the program defines []: the Array answers its
# element, whether that class is constructed or not.
S = Struct.new(:a, :b) do
  def at(i) = "S#{i}"
end
[S.new(1, 2), [7, 8], "s"].each { |v| p((v.at(0) rescue $!.class)) }
class P0
  def [](x) = :emi
end
class Q
  def at(i) = "Q#{i}"
end
class P
  def [](x) = :emi
end
class MyA < Array
  def [](i) = :own
end
m = MyA.new([4, 5])
[Q.new, [7, 8], "s", P.new, m, nil, [1.5, nil]].each do |v|
  p((v.at(0) rescue $!.class), (v.at(-1) rescue $!.class), (v.at(9) rescue $!.class))
end
p m[0], P.new[1]
