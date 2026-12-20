class SubHash < Hash
  def eql?(other) = super
end

h = SubHash.new
h[:a] = 1
p h.eql?({ a: 1.0 })
p h.eql?({ a: 1 })
p h == { a: 1.0 }
p h.eql?(h)

p({ a: 1 }.eql?({ a: 1.0 }))
p({ a: 1 }.eql?({ a: 1 }))
p({ a: [1] }.eql?({ a: [1.0] }))
p({ a: [1] }.eql?({ a: [1] }))
p({ a: { b: 1 } }.eql?({ a: { b: 1.0 } }))
p({ a: 1 }.eql?(1))
p({ a: 1 }.eql?(nil))

class Val
  def initialize(x) = @x = x
  def ==(other) = true
  def eql?(other) = other.is_a?(Val) && @x.eql?(other.instance_variable_get(:@x))
end

p({ a: Val.new(1) }.eql?({ a: Val.new(1.0) }))
p({ a: Val.new(1) }.eql?({ a: Val.new(1) }))
p({ a: Val.new(1) } == { a: Val.new(1.0) })

# a nested Array or Hash subclass's own eql? answers for its value
class RA < Array
  def ==(other) = false
  def eql?(other) = false
end
class RH < Hash
  def eql?(other) = false
end
class RT < Array
  def eql?(other) = true
end
class Plain < Array; end
h = Hash.new
h[:a] = RA.new([1])
p h.eql?({ a: [1] })
p h.eql?(h)
p({ a: [RA.new([1])] }.eql?({ a: [[1]] }))
g = {}
g[:a] = RH.new.merge!(b: 1)
p g.eql?({ a: { b: 1 } })
p({ a: RT.new([1]) }.eql?({ a: [1.0] }))
p({ a: Plain.new([1]) }.eql?({ a: [1] }))
p({ a: Plain.new([1]) }.eql?({ a: [1.0] }))
p({ a: [1] }.eql?({ a: RA.new([1]) }))
x = {}; x[:s] = x
y = {}; y[:s] = y
p x.eql?(y)

# key-comparison mode (compare_by_identity)
ia = {}.compare_by_identity; ia[:a] = 1
ib = {}.compare_by_identity; ib[:a] = 1
p ia.eql?({ a: 1 })
p ia.eql?(ib)
p({}.compare_by_identity.eql?({}))
p({}.compare_by_identity.eql?({}.compare_by_identity))

# key traversal when a value's eql? deletes entries from either Hash
class DelKey
  def initialize(target, key) = (@t = target; @k = key)
  def eql?(other) = (@t.delete(@k); true)
end
ha = {}; hb = { k: Object.new, j: 2 }
ha[:k] = DelKey.new(ha, :k); ha[:j] = 1
p ha.eql?(hb)

ha2 = {}; hb2 = { k: Object.new, j: 2 }
ha2[:k] = DelKey.new(ha2, :j); ha2[:j] = 1
p ha2.eql?(hb2)

ha3 = {}; hb3 = { k: Object.new, j: 2 }
ha3[:k] = DelKey.new(hb3, :j); ha3[:j] = 1
p ha3.eql?(hb3)

# nested Array mutations during value eql?
class PopArr
  def initialize(arr) = @arr = arr
  def eql?(other) = (@arr.pop; true)
end
class PushArr
  def initialize(arr) = @arr = arr
  def eql?(other) = (@arr.push(99); true)
end
ax1 = []; ay1 = [Object.new, 2]; ax1 << PopArr.new(ay1) << 1
p({ a: ax1 }.eql?({ a: ay1 }))
ax2 = []; ay2 = [Object.new, 2]; ax2 << PopArr.new(ax2) << 1
p({ a: ax2 }.eql?({ a: ay2 }))
ax3 = []; ay3 = [Object.new, 1]; ax3 << PushArr.new(ax3) << 1
p({ a: ax3 }.eql?({ a: ay3 }))
ax4 = []; ay4 = [Object.new, 1]; ax4 << PushArr.new(ay4) << 1
p({ a: ax4 }.eql?({ a: ay4 }))
