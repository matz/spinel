# Edge cases for mixed-type array insert, set operations, join, flatten!,
# repeat, product, zip, compact, replace, concat, and sort_by.

def make_mixed(*elems)
  a = ["_", 0]
  a.clear
  elems.each { |e| a << e }
  a
end

def box_any(x)
  [x, "_"][0]
end

class Item
  attr_reader :id, :key
  def initialize(id, key)
    @id = id
    @key = key
  end
  def hash
    @key.hash
  end
  def eql?(other)
    other.is_a?(Item) && @key.eql?(other.key)
  end
  def inspect
    "Item(#{@id},#{@key})"
  end
end

class StrLike
  def initialize(s) = @s = s
  def to_str = @s
end

class AryLike
  def initialize(a) = @a = a
  def to_ary = @a
end

class NilAryLike
  def to_ary = nil
  def to_s = "from_to_s"
end

class BadAryLike
  def to_ary = 42
end

class CustomToS
  def initialize(s) = @s = s
  def to_s = @s
end

class Mut
  def initialize(target) = @target = target
  def eql?(_other)
    @target.clear
    false
  end
  def inspect = "Mut"
end

class AsymA
  def hash = 0
  def eql?(other) = other.is_a?(AsymB)
  def inspect = "AsymA"
end

class AsymB
  def hash = 0
  def eql?(_other) = false
  def inspect = "AsymB"
end

class AsymSelf
  def hash = 0
  def eql?(other) = other.is_a?(AsymB) || other.is_a?(AsymSelf)
  def inspect = "AsymSelf"
end

class SepMutToS
  def initialize(sep, repl, ret)
    @sep = sep
    @repl = repl
    @ret = ret
  end
  def to_s
    @sep.replace(@repl)
    @ret
  end
end

# --- 1. Multi-argument insert across mixed and homogeneous arrays ---
puts "== insert =="

# Mixed array: start, middle, end, past end (nil gap), negative indices, n == 0, n == 1
a = box_any(make_mixed(1, "b", 3))
p a.insert(0, 10, 20)
p a.insert(2, :mid1, :mid2)
p a.insert(a.length, :end1, :end2)
p a.insert(a.length + 2, :gap1, :gap2)
p a.insert(-1, :tail1, :tail2)
p a.insert(-(a.length + 1), :head1, :head2)
p a.insert(0)
p a.insert(-100)
p a.insert(100)
p a.insert(1, :single)

# Out-of-range negative index raises IndexError
begin
  box_any(make_mixed(1, 2)).insert(-4, 9, 10)
rescue IndexError => e
  p [e.class, e.message]
end

# Shifted mixed array (head offset > 0) + bulk insert
s = make_mixed(1, 2, 3, 4, 5, 6, 7, 8, 9, 10)
s.shift
s.shift
s.shift
p box_any(s).insert(0, 100, 101, 102)
p box_any(s).insert(2, 200, 201)

# Self-insert: a.insert(idx, *a)
a1 = make_mixed(1, "two", 3)
p box_any(a1).insert(1, *a1)
a2 = make_mixed(1, "two", 3)
p box_any(a2).insert(0, *a2)
a3 = make_mixed(1, "two", 3)
p box_any(a3).insert(-1, *a3)
a4 = make_mixed(1, "two", 3)
p box_any(a4).insert(5, *a4)

# Large bulk insert (> 64 elements to exercise heap staging paths)
big_ints = (0...80).to_a
ia = [1, 2, 3, 4, 5]
ia.shift
p box_any(ia).insert(1, *big_ints).length
p [ia[0], ia[1], ia[80], ia[81], ia.last]

# Integer array with nils inserted and gap past end
ia_nil = [10, 20]
p box_any(ia_nil).insert(1, nil, 15, nil)
p box_any(ia_nil).insert(7, 30, nil)

# Float array with ints, floats, nils, and > 64 elements
fa = [1.5, 2.5, 3.5]
fa.shift
p box_any(fa).insert(1, 10, 20.5, nil)
p box_any(fa).insert(8, 99.0, nil)
big_flts = (0...70).map { |i| i + 0.25 }
fa2 = [0.5, 1.5]
p box_any(fa2).insert(1, *big_flts).length
p [fa2[0], fa2[1], fa2[70], fa2[71]]

# String array with strings, nils, shifted head, and > 64 elements
sa = ["a", "b", "c", "d"]
sa.shift
p box_any(sa).insert(1, "x", nil, "y")
p box_any(sa).insert(8, "z", nil)
big_strs = (0...70).map { |i| "s#{i}" }
sa2 = ["first", "last"]
p box_any(sa2).insert(1, *big_strs).length
p [sa2[0], sa2[1], sa2[70], sa2[71]]

# Object array bulk insert (including shifted head and nil gap)
oa = [Item.new(1, 1), Item.new(2, 2), Item.new(3, 3)]
oa.shift
p box_any(oa).insert(1, Item.new(10, 10), nil, Item.new(11, 11))
p box_any(oa).insert(7, Item.new(20, 20), Item.new(21, 21))

# Frozen arrays raise FrozenError even when inserting 0 elements
begin
  box_any(make_mixed(1, 2).freeze).insert(0)
rescue FrozenError => e
  p e.class
end
begin
  box_any(make_mixed(1, 2).freeze).insert(0, 3, 4)
rescue FrozenError => e
  p e.class
end
begin
  box_any([1, 2].freeze).insert(0)
rescue FrozenError => e
  p e.class
end

# --- 2. Set operations: uniq, uniq!, &, |, -, intersect? ---
puts "== set ops =="

# 0 vs 0.0 and custom hash/eql?
p make_mixed(0, 0.0, 1, 1.0, 0, 0.0).uniq
p(make_mixed(0, 0.0, 1) & make_mixed(0.0, 0, 2))
p(make_mixed(0, 0.0, 1) | make_mixed(0.0, 2, 1.0))
p(make_mixed(0, 0.0, 1, 1.0) - make_mixed(0, 1.0))

# Custom hash/eql? keeps first-occurrence object and order
u_items = make_mixed(Item.new(:a, 1), Item.new(:b, 2), Item.new(:c, 1), Item.new(:d, 3), Item.new(:e, 2))
p u_items.uniq
p box_any(u_items).uniq

# uniq! returns nil when unchanged, self when changed, handles shifted array and frozen
m1 = make_mixed(1, "a", 2.0, :s)
p m1.uniq!
p m1
m2 = make_mixed(0, 1, "a", 1, "a", 2, 3, 2)
m2.shift
p m2.uniq!
p m2
begin
  make_mixed(1, 2, 1).freeze.uniq!
rescue FrozenError => e
  p e.class
end
begin
  make_mixed(1, 2).freeze.uniq!
rescue FrozenError => e
  p e.class
end

# Asymmetric small & huge (0 hits, partial hits, all hits, duplicates in small, custom hash/eql?)
huge_ints = make_mixed(*(0...200).to_a)
p(make_mixed(300, 301, 302) & huge_ints)
p(make_mixed(150, 5, 300, 5, 10, 150) & huge_ints)
p(make_mixed(50, 10, 100, 10) & huge_ints)
p(make_mixed(0, 0.0, 1) & make_mixed(*(0...100).to_a, 0.0))

small_items = make_mixed(Item.new(:s1, 50), Item.new(:s2, 999), Item.new(:s3, 10), Item.new(:s4, 50))
huge_items = make_mixed(*(0...120).map { |i| Item.new(:"h#{i}", i) })
p(small_items & huge_items)

# Asymmetric small & huge where a single non-primitive element in b matches at most one slot in a
asym_a = make_mixed(AsymA.new, AsymA.new)
asym_b = make_mixed(AsymB.new, *(0...40).to_a)
p(asym_a & asym_b)

# Asymmetric small & huge where left deduplication would have dropped a matching element
asym_left = make_mixed(AsymB.new, AsymSelf.new)
asym_right = make_mixed(AsymSelf.new, *(1..40).to_a)
p(asym_left & asym_right)

# Asymmetric difference: huge - 4, huge - 5, huge - 16, huge - 20, small - huge, huge - [], [] - huge
p (huge_ints - make_mixed(0, 1, 2, 3)).length
p (huge_ints - make_mixed(0, 1, 2, 3, 4)).length
p (huge_ints - make_mixed(*(0...16).to_a)).length
p (huge_ints - make_mixed(*(0...20).to_a)).length
p (make_mixed(1, 2, 250) - huge_ints)
p (huge_ints - make_mixed()).length
p (make_mixed() - huge_ints)
# Mixed user object + primitives in a minus 16 primitives in b
mix_user = make_mixed(*(0...50).to_a, Item.new(:u, 1), Item.new(:u2, 2))
p (mix_user - make_mixed(*(0...10).to_a)).length

# Non-primitive #eql? mutating b during difference must invalidate cached set for subsequent primitives
mut_b = make_mixed(1, 2, 3, 4, 5, 6)
mut_a = make_mixed(1, 2, Mut.new(mut_b), 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18)
p(mut_a - mut_b)

# Union across empty, small, and large
p(make_mixed() | make_mixed())
p(make_mixed(1, "a", 1) | make_mixed("a", 2, 3))
p (make_mixed(*(0...80).to_a) | make_mixed(*(40...120).to_a)).length

# intersect? small, large, asymmetric
p make_mixed(1, 2, 3).intersect?(make_mixed(4, 5, 3))
p make_mixed(1, 2, 3).intersect?(make_mixed(4, 5, 6))
p make_mixed(199, 201).intersect?(huge_ints)
p make_mixed(201, 202).intersect?(huge_ints)
p huge_ints.intersect?(make_mixed(199, 201))
p huge_ints.intersect?(make_mixed(201, 202))
p make_mixed().intersect?(huge_ints)

# --- 3. join (fast path, general path, encodings, recursion, conversions) ---
puts "== join =="

# Fast path: ints, negative ints, zero, strings, nils
p make_mixed().join(",")
p make_mixed(42).join(",")
p make_mixed(0, -1, 123456789, -987654321, nil, "abc", "", "def").join(",")
p make_mixed(1, nil, 2, nil, 3).join
p make_mixed(1, 2, 3).join("")
p make_mixed("a\0b", "c\0d").join("\0")
p make_mixed("a\0b", 123, nil, "c").join("\0").bytes

# Boxed integer array join with nils and binary separator
boxed_ia = box_any([10, nil, -20, 0, 30])
p boxed_ia.join(",")
p boxed_ia.join("\0").bytes
j_bin_ia = box_any([1, 2]).join("\xff".b)
p [j_bin_ia.bytes, j_bin_ia.encoding.name]
j_asc_ia = box_any([1, 2]).join("a".b)
p [j_asc_ia, j_asc_ia.encoding.name == "ASCII-8BIT"]
j_nil_asc_ia = box_any([nil, 1]).join("a".b)
p [j_nil_asc_ia, j_nil_asc_ia.encoding.name == "ASCII-8BIT"]
j_nil_bin_ia = box_any([nil, 1]).join("\xff".b)
p [j_nil_bin_ia.bytes, j_nil_bin_ia.encoding.name]
ia_with_nil = [1, 2]
ia_with_nil[0] = nil
j_typed_nil_asc = box_any(ia_with_nil).join("a".b)
p [j_typed_nil_asc, j_typed_nil_asc.encoding.name == "ASCII-8BIT"]
j_typed_nil_bin = box_any(ia_with_nil).join("\xff".b)
p [j_typed_nil_bin.bytes, j_typed_nil_bin.encoding.name]

# Nested arrays of multiple kinds
nested_mix = make_mixed(1, [2, 3], ["x", "y"], [1.5, 2.5], make_mixed(nil, "z"))
p nested_mix.join("-")

# Custom conversions: #to_str, #to_ary, #to_s precedence
p make_mixed(StrLike.new("SL"), AryLike.new([1, 2]), NilAryLike.new, CustomToS.new("CS")).join(":")
begin
  make_mixed(BadAryLike.new).join(",")
rescue TypeError => e
  p e.class
end

# Separator mutated in place by element #to_s during join (short, growing, binary, clear)
msep1 = +","
p make_mixed(SepMutToS.new(msep1, "x", "A"), "B", "C").join(msep1)
msep2 = +","
p make_mixed(SepMutToS.new(msep2, "X" * 40, "A"), "B").join(msep2)
msep3 = +","
mres3 = make_mixed(SepMutToS.new(msep3, "\xff".b, "A"), "B").join(msep3)
p [mres3.bytes, mres3.encoding.name]
msep4 = +","
p make_mixed(SepMutToS.new(msep4, "", "A"), "B", "C").join(msep4)

# Recursive array join (direct and via #to_ary and via self-clearing #to_s)
cyc = make_mixed(1, 2)
cyc << cyc
begin
  cyc.join(",")
rescue ArgumentError => e
  p [e.class, e.message]
end

cyc_arr = []
cyc_obj = AryLike.new(cyc_arr)
cyc_arr << cyc_obj
begin
  make_mixed(cyc_obj).join(",")
rescue ArgumentError => e
  p [e.class, e.message]
end

# Indirect cyclic array join: a -> b -> a
cyc_a = make_mixed(1)
cyc_b = make_mixed(2, cyc_a)
cyc_a << cyc_b
begin
  cyc_a.join(",")
rescue ArgumentError => e
  p [e.class, e.message]
end

# Mixed encodings in join (both fast path and general path)
e1 = make_mixed("a", "\xff".b).join
p [e1.bytes, e1.encoding.name]
e2 = make_mixed("a".b, "\u00e9").join
p [e2.bytes, e2.encoding.name]
e3 = make_mixed("\u00e9", "a".b).join
p [e3.bytes, e3.encoding.name]
e4 = make_mixed("\xff".b, "a").join
p [e4.bytes, e4.encoding.name]
e5 = make_mixed("\xff".b).join("\u00e9")
p [e5.bytes, e5.encoding.name]
e6 = make_mixed("a".b, 1).join
p [e6, e6.encoding.name]
e7 = make_mixed(1, "a".b).join
p [e7, e7.encoding.name == "ASCII-8BIT"]

# Many ASCII binary items after UTF-8 non-ASCII (O(N), no incompatibility)
many_mixed_enc = make_mixed("\u00e9")
200.times { many_mixed_enc << "ab".b }
em = many_mixed_enc.join(",")
p [em.bytesize, em.encoding.name]

# Incompatible encodings raise Encoding::CompatibilityError (fast path and general path)
begin
  make_mixed("\u00e9", "\xff".b).join
rescue Encoding::CompatibilityError => e
  p [e.class, e.message]
end
begin
  make_mixed("\xff".b, "\u00e9").join
rescue Encoding::CompatibilityError => e
  p [e.class, e.message]
end
begin
  make_mixed(CustomToS.new("\u00e9"), "\xff".b).join
rescue Encoding::CompatibilityError => e
  p [e.class, e.message]
end

# --- 4. flatten!, Array#*, product, zip, compact, replace, concat, sort_by ---
puts "== bulk builders =="

# flatten! (normal, shifted, depth, unchanged returns nil, frozen)
fl1 = make_mixed(0, [1, [2, 3]], "x", [4, [5]])
fl1.shift
p fl1.flatten!
p fl1
fl2 = make_mixed(1, "a", 2)
p fl2.flatten!
fl3 = make_mixed(0, [1, [2, [3]]])
fl3.shift
p fl3.flatten!(1)
p fl3.flatten!(0)
begin
  make_mixed(1, [2]).freeze.flatten!
rescue FrozenError => e
  p e.class
end

# Array#* (boxed repeat: 0, 1, 2, 7, 50, empty, negative)
rsrc = box_any(make_mixed(1, "a", nil))
p rsrc * 0
p rsrc * 1
p rsrc * 2
p (rsrc * 7).length
p (rsrc * 50).length
p (box_any(make_mixed()) * 1000)
begin
  rsrc * -1
rescue ArgumentError => e
  p e.class
end

# product
p make_mixed(1, "a").product(make_mixed(2, 3))
p make_mixed(1, 2).product([3, 4], ["x"])
p make_mixed(1, 2).product([])
p make_mixed(1, 2).product(AryLike.new(["p", "q"]))

# zip
p make_mixed(1, "a", 3).zip([10, 20], make_mixed(:x))
p make_mixed().zip([1, 2])
p box_any(make_mixed(1, 2)).zip([3, 4, 5])

# compact
p make_mixed(nil, 1, nil, "a", nil, false, nil).compact
p make_mixed(nil, nil, nil).compact
p make_mixed(1, "a", 2).compact
p make_mixed().compact

# replace (normal, empty, shifted, self-replace, different source kind, frozen)
rp = make_mixed(0, 1, 2, 3, 4)
rp.shift
rp.shift
p rp.replace(make_mixed("a", "b", "c", "d", "e", "f"))
p rp.replace(make_mixed())
p rp.replace(rp)
p rp.replace([10, 20, 30])
begin
  make_mixed(1, 2).freeze.replace(make_mixed(3))
rescue FrozenError => e
  p e.class
end

# concat (normal, empty, self-concat, shifted, frozen)
cc = make_mixed(0, 1, "a")
cc.shift
p cc.concat(make_mixed(2, "b"))
p cc.concat(cc)
p cc.concat(make_mixed())
begin
  make_mixed(1).freeze.concat(make_mixed(2))
rescue FrozenError => e
  p e.class
end

# sort_by
sb = make_mixed([3, "c"], [1, "a1"], [2, "b"], [1, "a2"])
p sb.sort_by { |x| x[0] }
p make_mixed().sort_by { |x| x }
