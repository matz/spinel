# Regression test for runtime GC rooting across allocating paths
# (sp_poly_arr_writeback, sp_dir_glob_multi, sp_poly_first, slice!, puts).

def sort_boxed_strings(box)
  box.sort!
end

sa = ["delta", "alpha", "charlie", "bravo"]
boxes = [sa, [3, 1, 2]]
sort_boxed_strings(boxes[0])
p sa

# StrArray#slice! and PtrArray#slice!
s2 = ["a", "b", "c", "d", "e"]
p s2.slice!(1, 3)
p s2

class Item
  def initialize(v)
    @v = v
  end
  attr_reader :v
end

pa = [Item.new(1), Item.new(2), Item.new(3), Item.new(4)]
sl = pa.slice!(1, 2)
p sl.map(&:v)
p pa.map(&:v)

# Dir.glob with a freshly built array of patterns (sp_dir_glob_multi)
pats = [File.join("test", "rt_gc_root_stress.rb"), File.join("test", "no_such_file_xyz_*.rb")]
p Dir.glob(pats)

# Boxed Enumerable#first (sp_poly_first)
class BoxEnum
  include Enumerable
  def each
    yield "first_elem"
    yield "second_elem"
  end
end

enums = [BoxEnum.new, [10, 20]]
p enums[0].first
p enums[1].first
