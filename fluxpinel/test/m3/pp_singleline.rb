# PP.singleline_pp
require "pp"
class Pt; def initialize = (@a, @b = 1, "x" * 90); end
p PP.singleline_pp({ a: 1 }, +""), PP.singleline_pp((1..60).to_a, +"") == (1..60).to_a.inspect
p PP.singleline_pp(Pt.new, +"").sub(/0x\h+/, "0x").size, PP.singleline_pp([nil, :a, 1.5], +"x")
