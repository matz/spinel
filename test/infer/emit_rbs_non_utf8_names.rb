# encoding: Shift_JIS
# --emit-rbs leaves out a method whose name is not UTF-8 (a Shift_JIS
# source keeps its bytes), which an RBS file cannot hold, and declares the
# others.
class Shop
  def 値段 = 100
  def count = 2
end
p Shop.new.値段, Shop.new.count
