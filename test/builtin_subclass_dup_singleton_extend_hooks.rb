# spinel: share
# Multi-layer extend clone hooks must dispatch the link matching the
# object's current cls_id (not skip directly to the visible class).
module M1
  def initialize_clone(o, freeze: nil)
    super
    @tag = :m1
  end
end
module M2
  def initialize_clone(o, freeze: nil)
    super
    @tag = :m2
  end
end
module M3
  def initialize_clone(o, freeze: nil)
    super
    @tag = :m3
  end
end
module MC
  def initialize_copy(o)
    super
    @tag = :mc
  end
end

class Word < String
  attr_reader :tag
end
class List < Array
  attr_reader :tag
end
class Table < Hash
  attr_reader :tag
end

# 2-layer extend on Word (typed & boxed, clone, freeze: true/false, dup.clone).
w = Word.new("a")
w.extend(M1)
c1 = w.clone
b1 = [w, 1].first.clone
w.extend(M2)
p [c1.tag, b1.tag, c1.clone.tag, [c1, 1].first.clone.tag, w.clone.tag, [w, 1].first.clone.tag]
p [c1.clone(freeze: true).frozen?, c1.clone(freeze: true).tag, w.freeze.clone(freeze: false).frozen?, w.clone(freeze: false).tag]
p [w.dup.tag, w.dup.clone.tag, [w.dup, 1].first.clone.tag]

# 3-layer extend on Word.
w3 = Word.new("xyz")
w3.extend(M1)
a1 = w3.clone
w3.extend(M2)
a2 = w3.clone
b2 = [w3, 1].first.clone
w3.extend(M3)
p [a1.tag, a1.clone.tag, a2.tag, b2.tag, a2.clone.tag, [a2, 1].first.clone.tag, w3.clone.tag, [w3, 1].first.clone.tag, w3.dup.clone.tag]

# Mixed initialize_copy (M1) + initialize_clone (M2) on Array & Hash subclasses.
ls = List.new([1, 2])
ls.extend(MC)
l1 = ls.clone
ls.extend(M2)
p [l1.tag, l1.to_a, l1.clone.tag, [l1, 1].first.clone.tag, ls.clone.tag, ls.clone.to_a, ls.dup.clone.tag, ls.dup.clone.to_a]

tb = Table.new
tb["k"] = 7
tb.extend(MC)
h1 = tb.clone
tb.extend(M2)
p [h1.tag, h1["k"], h1.clone.tag, [h1, 1].first.clone.tag, tb.clone.tag, tb.clone["k"], tb.dup.clone.tag, tb.dup.clone["k"]]
