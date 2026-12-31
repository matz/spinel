# `&method(:name)` in a class or module body: the Method is of the class or module, whose class method or const_get it
# calls.
module U
  def self.up(x) = [x, x]
  A1 = %i[a b]
  A2 = %i[c]
  Mapped = [:A1].map(&method(:up))
  Flat = [:A1, :A2].flat_map(&method(:const_get))
  Found = constants.grep(/^A/).sort.flat_map(&method(:const_get))
  all = proc { |name| constants.grep(/#{name}/).sort.flat_map(&method(:const_get)) }
  All = all["^A"]
  Get = method(:const_get)
  p [3].map(&(k = method(:up))), k.call(1)
  p [method(:up)][0].call(2)
end
p U::Mapped, U::Flat, U::Found, U::All, U::Get.call(:A2)
class V
  def self.twice(x) = x * 2
  B = 7
  p [1, 2].map(&method(:twice)), [1, 2].flat_map(&method(:twice)), [:B].map(&method(:const_get))
end
begin
  module W
    [:x].each(&method(:nothing))
  end
rescue NameError => e
  puts e.message
end
