# A Struct `[]=` store through a boxed receiver that poly_recv_classes cannot
# trace (e.g. Array#first on an ivar read via instance_variable_get) must still
# widen container/object Struct members when the class facts place that Struct
# in the receiver's box.

Row = Struct.new(:name, :items, :meta, :count)
Tag = Struct.new(:label)

class Holder
  def initialize(rows)
    @rows = rows
  end

  def put(key, value)
    instance_variable_get(:@rows).first[key] = value
  end

  def rows
    @rows
  end
end

# Array-typed member widened by Integer store
h1 = Holder.new([Row.new("a", ["x", "y"], { k: 1 }, 10)])
h1.put("items", 5)
p [:items_int, h1.rows.first.items]

# Hash-typed member widened by Symbol store, and Integer member by Tag object
h2 = Holder.new([Row.new("b", ["z"], { k: 2 }, 20)])
h2.put(:meta, :replaced)
h2.put(:count, Tag.new("ok"))
p [:meta_sym, h2.rows.first.meta]
p [:count_tag, h2.rows.first.count.class, h2.rows.first.count.label]

# Store via integer offset through boxed receiver
h3 = Holder.new([Row.new("c", ["p"], { k: 3 }, 30)])
h3.put(1, "plain_str")
h3.put(2, [1, 2])
p [:offset_stores, h3.rows.first.items, h3.rows.first.meta]

# Unrelated Struct whose instances do not flow into Holder#put keeps working
Other = Struct.new(:arr, :hsh)
o = Other.new(["u", "v"], { a: 1 })
o.arr << "w"
p [:other_ok, o.arr, o.hsh]

# Nil-initialized Struct member written with a Struct object through a boxed
# receiver widens to poly rather than narrowing out later String writes.
NilRow = Struct.new(:slot)
hn = Holder.new([NilRow.new(nil)])
hn.put(:slot, Tag.new("from_nil"))
p [:nil_tag, hn.rows.first.slot.label]
nr = NilRow.new(nil)
nr.slot = "plain"
p [:nil_str, nr.slot]

# Splatted value in boxed Struct `[]=` flows element classes (Tag), not Array.
class SplatHolder
  def initialize(rows) = @rows = rows
  def put_splat(key, vals) = instance_variable_get(:@rows).first.[]=(key, *vals)
  def rows = @rows
end
SplatRow = Struct.new(:slot)
hs = SplatHolder.new([SplatRow.new(0)])
hs.put_splat(:slot, [Tag.new("from_splat")])
p [:splat_tag, hs.rows.first.slot.label]

class ScalarTag
  def initialize(label) = @label = label
  def label = @label
end
ScalarSplatRow = Struct.new(:slot)
hss = SplatHolder.new([ScalarSplatRow.new(0)])
hss.put_splat(:slot, ScalarTag.new("from_scalar_splat"))
p [:scalar_splat_tag, hss.rows.first.slot.label]
