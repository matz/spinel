class MyString < String
  def ==(b)
    "#{self}_" == b
  end
end
ma = MyString.new("a")
p ma == "a", ma != "a_", "a_" == ma, "a" != ma, ma != MyString.new("a_"), ma == ma
p "b" != ma, "a".!=(ma), !("a" == ma)
s = +"a"
p s != ma, s != MyString.new("b")
class PlainString < String
end
pa = PlainString.new("a")
p "a" != pa, "b" != pa, pa != "a", pa != "b"
class MyHash < Hash
  def ==(o) = false
end
h = MyHash.new
h[:a] = 1
p({a: 1} != h, {a: 1} == h, {a: 2} != h, h != {a: 1})
class MyArray < Array
  def ==(o) = false
end
a = MyArray.new([1])
p [1] != a, [1] == a, [2] != a, a != [1]
