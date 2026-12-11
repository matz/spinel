# spinel: gc-stress
# Hash#fetch and Hash#delete on typed hashes: hits, misses, stored nil
# values, defaults that fetch must ignore, and nullable (okey) keys.
si = { "a" => 1, "b" => 2 }
p si.fetch("a")
begin
  si.fetch("zz")
rescue KeyError => e
  puts "KeyError"
end
p si.delete("a")
p si.delete("a")
p si

ii = { 1 => 10, 2 => 20 }
p ii.fetch(2)
p ii.delete(1)
p ii.delete(99)
p ii

ss = { "x" => "one", "y" => "two" }
p ss.fetch("y")
p ss.delete("x")
p ss.delete("x")
p ss

is = { 1 => "one", 2 => "two" }
p is.fetch(1)
p is.delete(2)
p is.delete(2)

sym = { a: 1, b: "two" }
p sym.fetch(:b)
p sym.delete(:a)
p sym.delete(:a)

pp = { 1 => "one", "two" => 2 }
p pp.fetch("two")
p pp.delete(1)
p pp.delete(1)

sp = { "a" => 1, "b" => "two" }
p sp.fetch("b")
p sp.delete("a")
p sp.delete("a")

# stored nil values: fetch answers nil, delete answers nil and removes
nv = { "a" => nil, "b" => 2 }
p nv.fetch("a")
p nv.fetch("b")
p nv.delete("a")
p nv.key?("a")
p nv.delete("a")

nvs = { "a" => nil, "b" => "x" }
p nvs.fetch("a")
p nvs.delete("a")
p nvs.key?("a")

# fetch ignores a plain default and a default proc
d = Hash.new(7)
d["a"] = 1
p d.fetch("a")
begin
  d.fetch("zz")
rescue KeyError
  puts "KeyError"
end
p d.delete("zz")

dp = Hash.new { |h, k| h[k] = 5 }
p dp.fetch("a") rescue puts "KeyError"
p dp["a"]
p dp.fetch("a")
p dp.delete("a")

# nullable keys (okey): nil key misses fetch and deletes nothing
keys = [1, nil, 2]
ih = { 1 => "one", 2 => "two" }
keys.each do |k|
  begin
    p ih.fetch(k)
  rescue KeyError
    puts "KeyError"
  end
  p ih.delete(k)
end
p ih

ih2 = { 1 => 10, 2 => 20 }
keys.each do |k|
  begin
    p ih2.fetch(k)
  rescue KeyError
    puts "KeyError"
  end
  p ih2.delete(k)
end
p ih2

# frozen delete raises
f = { "a" => 1 }.freeze
begin
  f.delete("a")
rescue FrozenError
  puts "FrozenError"
end
p f.fetch("a")

# order after deletes and reinsertion
o = {}
30.times { |i| o["k#{i}"] = i }
30.times { |i| o.delete("k#{i}") if i.even? }
p o.keys
p o.values
o["k0"] = 100
p o.fetch("k0")
p o.keys.last

# Integer-valued hashes holding nil (vnil): fetch answers the nil, and a
# plain Integer read of a stored nil raises TypeError
def maybe_int(x)
  x > 0 ? x : nil
end
vn = {}
vn["a"] = maybe_int(1)
vn["b"] = maybe_int(-1)
p vn.fetch("a")
p vn.fetch("b")
p vn.delete("b")
p vn.key?("b")
begin
  vn.fetch("zz")
rescue KeyError
  puts "KeyError"
end
ivn = {}
ivn[1] = maybe_int(10)
ivn[2] = maybe_int(-1)
p ivn.fetch(1)
p ivn.fetch(2)
p ivn.delete(2)
p ivn.delete(2)

# nil receivers: uninitialized typed ivars raise NoMethodError on both
# fetch and delete (never KeyError, never a silent nil), okey nil keys too
class HashBox
  def init_all
    @si = { "a" => 1 }
    @ii = { 1 => 10 }
    @ss = { "a" => "x" }
    @is = { 1 => "x" }
    @sp = { "a" => 1, "b" => "x" }
    @sym = { a: 1, b: "x" }
    @pp = { 1 => "x", "b" => 2 }
  end

  def test_nil_ivars(okey_nil)
    begin; x = @si.fetch("a"); puts "si.fetch: OK #{x}"; rescue => e; puts "si.fetch: #{e.class}"; end
    begin; x = @si.delete("a"); puts "si.delete: OK #{x}"; rescue => e; puts "si.delete: #{e.class}"; end
    begin; x = @ii.fetch(okey_nil); puts "ii.fetch(okey): OK #{x}"; rescue => e; puts "ii.fetch(okey): #{e.class}"; end
    begin; x = @ii.delete(okey_nil); puts "ii.delete(okey): OK #{x}"; rescue => e; puts "ii.delete(okey): #{e.class}"; end
    begin; x = @ss.fetch("a"); puts "ss.fetch: OK #{x}"; rescue => e; puts "ss.fetch: #{e.class}"; end
    begin; x = @ss.delete("a"); puts "ss.delete: OK #{x}"; rescue => e; puts "ss.delete: #{e.class}"; end
    begin; x = @is.fetch(okey_nil); puts "is.fetch(okey): OK #{x}"; rescue => e; puts "is.fetch(okey): #{e.class}"; end
    begin; x = @is.delete(okey_nil); puts "is.delete(okey): OK #{x}"; rescue => e; puts "is.delete(okey): #{e.class}"; end
    begin; x = @sp.fetch("a"); puts "sp.fetch: OK #{x}"; rescue => e; puts "sp.fetch: #{e.class}"; end
    begin; x = @sp.delete("a"); puts "sp.delete: OK #{x}"; rescue => e; puts "sp.delete: #{e.class}"; end
    begin; x = @sym.fetch(:a); puts "sym.fetch: OK #{x}"; rescue => e; puts "sym.fetch: #{e.class}"; end
    begin; x = @sym.delete(:a); puts "sym.delete: OK #{x}"; rescue => e; puts "sym.delete: #{e.class}"; end
    begin; x = @pp.fetch(1); puts "pp.fetch: OK #{x}"; rescue => e; puts "pp.fetch: #{e.class}"; end
    begin; x = @pp.delete(1); puts "pp.delete: OK #{x}"; rescue => e; puts "pp.delete: #{e.class}"; end
  end
end

box = HashBox.new
box.init_all if ARGV.length > 99
box.test_nil_ivars([1, nil][ARGV.length > 99 ? 0 : 1])
