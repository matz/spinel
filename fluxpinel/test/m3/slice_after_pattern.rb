# slice_before and slice_after take a pattern (===) or a block, on an Array, a Hash, a Range, a program
# Enumerable class and an Enumerator such as String#each_line. They answer an Array here, where CRuby answers an Enumerator.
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
p Coll.new.each_entry.slice_after(2).to_a
p Coll.new.to_enum.slice_before(3).to_a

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
p ("a".."c").slice_after("b").to_a
p ("a".."c").slice_before("b").to_a
p ("a".."c").slice_after { |x| x == "b" }.to_a
p ("a".."c").slice_before { |x| x == "b" }.to_a
p ("a"..."d").slice_after("b").to_a
p (:a..:c).slice_after(:b).to_a
p (:a..:c).slice_before { |x| x == :b }.to_a
p Coll.new.slice_after { |x| x == 2 }.to_a
p Coll.new.slice_after(2..3).to_a
p Coll.new.slice_before { |x| x == 2 }.to_a
p [].slice_after(1).to_a
p "".each_line.slice_after(/x/).to_a
begin
  [1, 2].slice_after
rescue ArgumentError => e
  puts e.message
end
begin
  [1, 2].slice_before(1) { true }
rescue ArgumentError => e
  puts e.message
end
begin
  [1, 2].slice_before
rescue ArgumentError => e
  puts e.message
end
begin
  [1, 2].slice_after(1, 2)
rescue ArgumentError => e
  puts e.message
end
begin
  [1, 2].slice_after(1) { true }
rescue ArgumentError => e
  puts e.message
end
[[(..3), :slice_after, [1, 2]], [(..3), :slice_before, [1, 2]], [(1..), :slice_after, []], [{ a: 1 }, :slice_before, []],
 ["a\nb".each_line, :slice_after, [1, 2]]].each do |recv, name, args|
  recv.public_send(name, *args)
rescue ArgumentError => e
  puts e.message
end
