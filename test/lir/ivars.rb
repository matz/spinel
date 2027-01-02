# frozen_string_literal: true
# Instance methods on plain user classes: scalar, String-handle, and object
# ivars, self-receiver instance calls, GC write barriers on pointer ivar
# stores, frozen-class store refusal, and other-object call refusal.

class Box
  attr_reader :val, :tag, :nxt
  def initialize(val, tag, nxt)
    @val = val
    @tag = tag
    @nxt = nxt
  end

  def self.get_val = 999
  def get_val = @val
  def get_tag = @tag
  def get_nxt = @nxt

  def bump(d)
    @val += d
    self.scaled
  end

  def scaled
    get_val * 2 + 1
  end

  def set_tag(t)
    @tag = t
    @tag
  end

  def replace_nxt(other)
    old = @nxt
    @nxt = other
    old
  end

  # Reads @val before a collecting call that mutates @val, verifying LIR_STAYS
  # prevents sinking the ivar read past the call.
  def read_across_mutate(d)
    old = @val
    bump(d)
    old * 100 + @val
  end

  # Calls a method on another Box instance (must be refused in Step 1).
  def other_val(other)
    other.get_val
  end

  # Setter assignments evaluate to the assigned RHS, not the writer's return
  # value: value-position setter calls must be refused in Step 1 while
  # statement-position calls and desugared index-writes still lower.
  def w=(v)
    @val = v
    10
  end

  def []=(i, v)
    @val = i + v
    999
  end

  def set_w_stmt(x)
    self.w = x
    @val
  end

  def set_w_val(x)
    y = (self.w = x)
    y
  end

  def set_w_ret(x)
    self.w = x
  end

  def set_idx_val(x)
    y = (self[1] = x)
    y
  end

  # Same-class calls carrying a literal block or &arg must be refused in Step 1.
  def call_with_blk = get_val { 1 }
  def call_with_bad_amp = get_val(&123)
end

# Unrelated class whose get_val yields keeps literal blocks on get_val calls
# from being stripped by unused-block desugaring, so Box#call_with_blk exercises
# lower_direct_call's block refusal directly.
class OtherYield
  def get_val = yield
end

class Pair
  attr_reader :a, :b
  def initialize(a, b)
    @a = a
    @b = b
  end
  def clear
    @a = @b = nil
  end
end

# Instances of FrozenBox are frozen at runtime, so ivar stores require a frozen
# check and must be refused by Step 1 while reads still lower.
class FrozenBox
  def initialize(x)
    @x = x
  end
  def get = @x
  def set(v)
    @x = v
  end
end

def mk(n, nxt) = Box.new(n, "init", nxt)

b = mk(10, nil)
p b.get_val, b.bump(5), b.scaled, b.read_across_mutate(3)
p b.set_tag("hello"), b.get_tag
p b.other_val(mk(42, nil))

# Exercise GC write barriers on pointer ivar stores under frequent collection.
i = 0
while i < 400
  nb = mk(i, b)
  prev = b.replace_nxt(nb)
  b.set_tag(i % 2 == 0 ? "even" : "odd")
  i += 1
end
p b.get_nxt.get_val, b.get_tag

fb = FrozenBox.new(7)
p fb.get
fb.set(8)
p fb.get
fb.freeze
begin
  fb.set(9)
rescue FrozenError => e
  p e.message.include?("frozen")
end

p Box.get_val, b.call_with_blk
begin
  b.call_with_bad_amp
rescue TypeError => e
  p e.message.include?("Proc")
end

pr = Pair.new("x", "y")
pr.clear
p pr.a, pr.b

sb = mk(0, nil)
p sb.set_w_stmt(5), sb.get_val
p sb.set_w_val(7), sb.get_val
p sb.set_w_ret(9), sb.get_val
p sb.set_idx_val(11), sb.get_val
