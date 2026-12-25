# slice_after given a pattern and a block
def msg
  p yield
rescue ArgumentError => e
  puts e.message
end
msg { [1, 2].slice_after(2) { |x| x == 1 } }
msg { ["a", 1].slice_after(2) { } }
msg { [].slice_after(2) { } }
msg { (1..3).slice_after(2) { } }
msg { {a: 1}.slice_after(2) { } }
msg { [1].each.slice_after(2) { } }
msg { [1].slice_after((puts "pattern"; 2)) { } }
msg { [1].slice_after(1, 2) { } }
msg { [1].slice_after(1, 2) }
msg { [1].slice_after }
msg { [1].slice_before(2) { } }
x = [1, [1, 2]][1]
msg { x.slice_after(4) { } }
msg { x.slice_before(4) { } }
class W
  include Enumerable
  def each = (yield 1; yield 2; yield 3)
end
msg { W.new.slice_after(2) { } }
msg { W.new.slice_after(2).to_a }
msg { x.slice_after(1).to_a }
msg { [1, 2, 3].slice_after { |v| v == 2 }.to_a }
msg { [1, 2, 3].slice_after(2).to_a }
