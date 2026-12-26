# A block index on a value of any class asks whether the value is an instance
# of a class without Enumerable: one test of a set of classes, where it was one
# `||` a class, nested as deep as the program has classes.
class Shelf
  def index = yield(2) ? "shelf" : nil
end
class Rack < Shelf; end

class K00; def id = 0; end
module M00; end
class K01; def id = 1; end
class K02; def id = 2; end
class K03; def id = 3; end
module M03; end
class K04; def id = 4; end
class K05; def id = 5; end
class K06; def id = 6; end
module M06; end
class K07; def id = 7; end
class K08; def id = 8; end
class K09; def id = 9; end
module M09; end
class K10; def id = 10; end
class K11; def id = 11; end
class K12; def id = 12; end
module M12; end
class K13; def id = 13; end
class K14; def id = 14; end
class K15; def id = 15; end
module M15; end
class K16; def id = 16; end
class K17; def id = 17; end
class K18; def id = 18; end
module M18; end
class K19; def id = 19; end
class K20; def id = 20; end
class K21; def id = 21; end
module M21; end
class K22; def id = 22; end
class K23; def id = 23; end
class K24; def id = 24; end
module M24; end
class K25; def id = 25; end
class K26; def id = 26; end
class K27; def id = 27; end
module M27; end
class K28; def id = 28; end
class K29; def id = 29; end
class K30; def id = 30; end
module M30; end
class K31; def id = 31; end
class K32; def id = 32; end
class K33; def id = 33; end
module M33; end
class K34; def id = 34; end
class K35; def id = 35; end
class K36; def id = 36; end
module M36; end
class K37; def id = 37; end
class K38; def id = 38; end
class K39; def id = 39; end
module M39; end
class List < Array; end
class Oops < StandardError; end
class Bag
  include Enumerable
  def each = yield(2)
end
ALL = [K00.new, K01.new, K02.new, K03.new, K04.new, K05.new, K06.new, K07.new, K08.new, K09.new, K10.new, K11.new, K12.new, K13.new, K14.new, K15.new, K16.new, K17.new, K18.new, K19.new, K20.new, K21.new, K22.new, K23.new, K24.new, K25.new, K26.new, K27.new, K28.new, K29.new, K30.new, K31.new, K32.new, K33.new, K34.new, K35.new, K36.new, K37.new, K38.new, K39.new]

def place(v)
  v.index { |x| x == 2 }.inspect
rescue NoMethodError
  "none"
end

puts place([1, 2]), place([3]), place(Shelf.new), place(Rack.new), place(List.new([5, 2]))
puts place(Oops.new("x")), place(Bag.new), place(nil), place(7), place({2 => 3})
p ALL.map { |k| place(k) }.uniq, ALL.sum(&:id)
