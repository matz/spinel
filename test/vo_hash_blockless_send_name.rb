# Regression coverage for blockless Hash.new detection and computed send-name
# propagation across cyclic locals, ivars, and mutually recursive parameters.

def cyclic_blockless_hash(flag)
  if false
    a = b
    b = a
    p a.default_proc
  end
  h = flag ? {} : Hash.new
  p h.default_proc
  # Non-plain writes (&&=, multi-assign) must not fold default_proc to nil
  h2 = Hash.new
  h2 &&= Hash.new { |_, k| k * 3 }
  p h2.default_proc.nil?
  h3 = {}
  h3, _ = [Hash.new { |_, k| k + 1 }, 1]
  p h3.default_proc.nil?
  # Inline receiver with side effect must still evaluate the side effect
  p((puts("side_effect"); {}).default_proc)
end

cyclic_blockless_hash(false)
cyclic_blockless_hash(true)

class Target
  def op_1; "one"; end
  def op_2; "two"; end
  def op_3; "three"; end
end

def fwd_a(obj, name, n)
  n > 0 ? fwd_b(obj, name, n - 1) : obj.send(name)
end

def fwd_b(obj, name, n)
  n > 0 ? fwd_a(obj, name, n - 1) : obj.send(name)
end

t = Target.new
p fwd_a(t, :op_1, 0)
p fwd_a(t, :"op_#{1 + 1}", 1)
p fwd_b(t, :"op_#{1 + 2}", 2)

class IvarSender
  def initialize(n)
    @a = @m if false
    @m = @a if false
    @m = :"op_#{n}"
  end

  def call_on(obj)
    obj.send(@m)
  end
end

p IvarSender.new(2).call_on(t)
p IvarSender.new(3).call_on(t)

# Deep ternary aliases, nested write chains, and ||= with computed target.
def deep_send_aliases(obj, flag, n)
  a = :"op_#{n}"
  b = flag ? a : :op_1
  c = flag ? b : :op_1
  d = flag ? c : :op_1
  e = flag ? d : :op_1
  r1 = obj.public_send(e)
  w1 = w2 = w3 = w4 = w5 = w6 = w7 = w8 = w9 = :"op_#{n}"
  r2 = obj.public_send(w1)
  x = :"op_#{n}"
  r3 = obj.public_send(x ||= :op_1)
  [r1, r2, r3]
end

p deep_send_aliases(t, true, 2)
p deep_send_aliases(t, false, 3)

$vo_send_op = :name
p String.public_send($vo_send_op ||= :name)
