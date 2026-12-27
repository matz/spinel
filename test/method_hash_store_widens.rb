# A Hash whose store Method is taken holds whatever key and value the Method is
# handed, of another class than the Hash's own or nil.
def try(l)
  p [l, yield]
rescue => e
  p [l, e.class, e.message]
end
none = ["b", nil][1]
num = [5, nil][1]
h1 = { "a" => 1 }; h1.method(:store).call(:b, 1); try(1) { h1 }
h2 = { "a" => 1 }; m2 = h2.method(:store); m2.call(2, 1); try(2) { [h2, h2[2]] }
h3 = { "a" => 1 }; h3.method(:store).call("b", "z"); try(3) { h3 }
h4 = { "a" => 1 }; h4.method(:[]=).call("b", nil); try(4) { h4 }
h5 = { "a" => 1 }; h5.method(:[]=).call("b", 1.5); try(5) { h5.values }
h6 = { "a" => 1 }; try(6) { h6.method(:store).call(none, 1); h6 }
h7 = { "a" => "x" }; try(7) { h7.method(:store).call(none, "y"); h7 }
h8 = { a: 1 }; s = [:b, nil][1]; try(8) { h8.method(:store).call(s, 1); h8 }
h9 = { 1 => 2 }; try(9) { [num, 1].each_with_index(&h9.method(:store)); h9 }
h10 = { "a" => 1 }; g10 = h10; m10 = h10.method(:store); try(10) { m10.call(:q, 2); [g10, g10.size, m10.receiver] }
h11 = { "a" => 1 }; h11.method(:merge!).call({ b: 2 }); try(11) { h11 }
h12 = { "a" => 1 }; h12.method(:update).call({ 3 => "c" }); try(12) { h12 }
h13 = { "a" => 1 }; h13.method(:replace).call({ c: 3 }); try(13) { h13 }
def put(h, k, v) = h.method(:store).call(k, v)
h14 = { "a" => 1 }; put(h14, :z, 2.5); try(14) { h14 }
class Box
  def initialize = @h = { "a" => 1 }
  def set(k, v) = @h.method(:store).call(k, v)
  def total = @h.size
  attr_reader :h
end
b = Box.new; b.set(:k, "v"); b.set("a", 3); try(15) { [b.h, b.total, b.h["a"]] }
h16 = Hash.new(0); h16["n"] += 1; h16.method(:store).call(:s, "t"); try(16) { [h16, h16["none"]] }
h17 = { "a" => 1 }.dup; h17.method(:store).call(nil, 1); try(17) { h17 }
h18 = { "a" => 1, "b" => 2 }; h18.method(:store).call("c", 3); try(18) { [h18.sum { |_, v| v }, h18.keys.sort, h18.to_a] }
def show(h) = h.map { |k, v| "#{k}=#{v}" }.join(",")
try(19) { [show(h18), show({ "x" => 1 })] }
try(20) { { "a" => 1 }.method(:store).call(:b, "w") }
# the Method called where the capture is not in sight: from an instance
# variable's reader, a parameter, an Array, a block argument and a Proc
def shown(n)
  p [n, yield]
rescue TypeError, ArgumentError => e
  p [n, e.class, e.message]
end
class Store
  attr_reader :h
  def initialize; @h = {"a" => 1}; end
  def writer = @h.method(:store)
end
def put(m, k, v) = m.call(k, v)
shown(21) { q = Store.new; q.writer.call(:b, "s"); q.h }
shown(22) { h = {"a" => 1}; put(h.method(:store), :b, 2); h }
shown(23) { h = {"a" => 1}; put(h.method(:[]=), "b", "s"); h }
shown(24) { h = {"a" => 1}; [{b: 2}].each(&h.method(:merge!)); h }
shown(25) { h = {"a" => 1}; m = [h.method(:store)]; m[0].call(:b, 2); h }
shown(26) { h = {"a" => 1}; f = h.method(:replace); f.call({b: 2}); h }
shown(27) { h = {a: 1}; f = h.method(:store).to_proc; f.call("k", nil); h }
