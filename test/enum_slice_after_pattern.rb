# slice_after and slice_before take a pattern (===) or a block, on an Array, a Hash, a Range, a program
# Enumerable class and an Enumerator such as String#each_line, and return an Enumerator.
class Coll
  include Enumerable
  def each
    yield 1
    yield 2
    yield 3
    yield 4
  end
end

pem = "a\nEND CERTIFICATE\nb\nEND CERTIFICATE\n"
p pem.each_line.slice_after(/END CERTIFICATE/).map(&:join)
p "a\nEND\nb\nEND\n".each_line.slice_after(/END/).map(&:join)
p "a\nEND\nb\nEND\n".each_line.slice_before(/END/).map(&:join)
p "a\nEND\nb\n".each_line.slice_after { |l| l.start_with?("E") }.to_a
p "abcabc".each_char.slice_after("c").to_a
p "abcabc".each_char.slice_before("a").to_a
p "abc".each_byte.slice_after(98).to_a
p "x\ny\n".lines.slice_after("x\n").to_a
p [1, 2, 3].each.slice_after(&:odd?).to_a
p [1, 2, 3].each.slice_before(2).to_a
p [1, 2, 3, 4].each_slice(2).slice_after { |a| a[0] == 1 }.to_a

p [1, 2, 3, 4].slice_after(2).to_a
p [1, 2, 3, 4].slice_after { |x| x.even? }.to_a
p [1, 2, 3, 4].slice_before { |x| x.even? }.to_a
p [1, 2, 3, 4].slice_before(3).to_a
p [1, "a", 3].slice_after(String).to_a
p [1, 5, 9, 12].slice_after(5..9).to_a
p({ a: 1, b: 2, c: 3 }.slice_after { |k, v| v == 2 }.to_a)
p({ a: 1, b: 2, c: 3 }.slice_before { |k, v| v == 2 }.to_a)
p({ a: 1, b: 2, c: 3 }.slice_after([:b, 2]).to_a)
p (1..6).slice_after { |x| x % 3 == 0 }.to_a
p (1..6).slice_after(3).to_a
p (1..6).slice_before(3).to_a
p Coll.new.slice_after { |x| x == 2 }.to_a
p Coll.new.slice_after(2..3).to_a
p Coll.new.slice_before { |x| x == 2 }.to_a
p [1, 2, 3].slice_after(2).class
p [1, 2, 3].slice_after(2).size, [1, 2, 3].slice_before(2).size
p [1, 2, 3].each.slice_after(2).size, "a\nb\n".each_line.slice_before(/b/).size
p [1, 2, 3].each.slice_after(2).count, "a\nb\n".each_line.slice_before(/b/).to_a.size
p "a\nb".each_line.slice_after(/a/).class
e = [1, 2, 3].slice_after(2)
p [e.next, e.next]
p [].slice_after(1).to_a
p "".each_line.slice_after(/x/).to_a
n = 6
p (1..n).each.slice_after(3).to_a
p (1..n).each.slice_before(Integer).to_a.size

module SlicePat
  VALUE = 2
  module Inner
    VALUE = 3
  end
end
p [1, 2, 3].each.slice_after(SlicePat::VALUE).to_a
p [1, 2, 3].each.slice_before(::SlicePat::Inner::VALUE).to_a
