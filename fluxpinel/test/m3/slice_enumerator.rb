# Enumerable#slice_before, slice_after, slice_when and chunk_while return a lazy
# Enumerator, check Enumerable membership before argument errors, and walk
# bounded and endless ranges including String ranges.

PairData = Data.define(:a)
Rec = Struct.new(:a, :b, :c)

class InfEnum
  include Enumerable
  def each
    i = 1
    loop do
      yield i
      i += 1
    end
  end
end

class MultiYield
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    yield 5, 6
  end
end

# Non-Enumerable receivers raise NoMethodError regardless of argument count.
[1, nil, true, false, :sym, "str", 1.5, Object.new, PairData.new(1)].each do |recv|
  %i[slice_after slice_before slice_when chunk_while].each do |m|
    [[], [1], [1, 2]].each do |args|
      begin
        recv.public_send(m, *args)
      rescue NoMethodError => e
        puts "#{recv.class}##{m}(#{args.size}): #{e.class}"
      end
    end
    [[], [1]].each do |args|
      begin
        recv.public_send(m, *args) { true }
      rescue NoMethodError => e
        puts "#{recv.class}##{m}(#{args.size}){}: #{e.class}"
      end
    end
  end
end

# Lazy Enumerator return value, size, next, re-iteration, and live mutation.
p [1, 2, 3].slice_after(2).class
p [1, 2, 3].slice_before(2).class
p [1, 2, 3].slice_when { |a, b| a == 2 }.class
p [1, 2, 3].chunk_while { |a, b| a < 2 }.class
p [
  [1, 2].slice_after(1).size,
  [1, 2].slice_before(1).size,
  [1, 2].slice_when { true }.size,
  [1, 2].chunk_while { true }.size
]

arr = [1, 2, 3]
e = arr.slice_after(2)
arr << 4
p [e.to_a, e.to_a, e.next, e.next]
p [
  [1, 2].slice_after(1).each { },
  [1, 2].slice_before(1).each { },
  [1, 2].slice_when { true }.each { },
  [1, 2].chunk_while { true }.each { }
]
begin
  e.next
rescue StopIteration => ex
  p [:stop_result, ex.result]
end

# Iteration errors on non-iterable ranges defer until iteration, while bad
# arguments raise ArgumentError immediately.
[(1.0..2.0), (..3), (.."d")].each do |r|
  en = r.slice_after(1)
  p en.class
  begin
    en.to_a
  rescue TypeError => ex
    p [ex.class, ex.message]
  end
  begin
    r.slice_after
  rescue ArgumentError => ex
    p [ex.class, ex.message]
  end
end

# slice_when and chunk_while arity checks on Enumerable receivers.
%i[slice_when chunk_while].each do |m|
  begin
    [1].public_send(m)
  rescue ArgumentError => ex
    p [m, :noblock, ex.message]
  end
  begin
    [1].public_send(m, 1)
  rescue ArgumentError => ex
    p [m, :arg_noblock, ex.message]
  end
  begin
    [1].public_send(m, 1) { true }
  rescue ArgumentError => ex
    p [m, :arg_block, ex.message]
  end
end

# Unbounded ranges, generators, and infinite Enumerable sources stream lazily.
p (1..Float::INFINITY).each.slice_after(3).first(1)
p (1..).each.slice_before(3).first(1)
p (1..).slice_before(3).first(1)
p (1..).slice_after(3).first(1)
p (1..).slice_before { |x| x % 3 == 0 }.first(2)
p (1..).slice_after { |x| x % 3 == 0 }.first(2)
p (1..).each.slice_before { |x| x % 3 == 0 }.first(2)
p (1..).each.slice_after { |x| x % 3 == 0 }.first(2)
p (1..).slice_when { |a, b| a % 3 == 0 }.first(2)
p (1..).chunk_while { |a, b| a % 3 != 0 }.first(2)
p (1..).each.slice_when { |a, b| a % 3 == 0 }.first(2)
p (1..).each.chunk_while { |a, b| a % 3 != 0 }.first(2)
p Enumerator.new { |y| loop { y << 1 } }.slice_after(1).first(2)
p Enumerator.new { |y| loop { y << 1 } }.slice_before(1).first(2)
p Enumerator.new { |y| loop { y << 1 } }.slice_after { |x| x == 1 }.first(2)
p Enumerator.new { |y| loop { y << 1 } }.slice_before { |x| x == 1 }.first(2)
p Enumerator.new { |y| i = 1; loop { y << i; i += 1 } }.slice_when { |a, b| a % 2 == 0 }.first(2)
p Enumerator.new { |y| i = 1; loop { y << i; i += 1 } }.chunk_while { |a, b| a % 2 != 0 }.first(2)
p ("a"..).slice_after("c").first(1)
p ("a"..).slice_before("c").first(1)
p ("a"..).slice_when { |a, b| a == "b" }.first(1)
p ("a"..).chunk_while { |a, b| a < "c" }.first(1)
p ((2**70)..).slice_after(2**70 + 1).first(1)
p ((2**70)..).slice_when { |a, b| a == 2**70 + 1 }.first(1)
p InfEnum.new.slice_after(3).first(1)
p InfEnum.new.slice_before(3).first(1)
p InfEnum.new.slice_when { |a, b| a % 2 == 0 }.first(2)
p InfEnum.new.chunk_while { |a, b| a % 2 != 0 }.first(2)
p (1..).lazy.slice_after(3).first(1)
p (1..).lazy.slice_before(3).first(1)
p (1..).slice_after { |x| x % 2 == 0 }.slice_before { |c| c[0] % 4 == 1 }.first(2)

# Bounded String and Symbol ranges.
p ("a".."d").slice_before("c").to_a
p ("a".."d").slice_after("b").to_a
p ("a".."d").slice_before { |s| s == "c" }.to_a
p ("a".."d").slice_after { |s| s == "b" }.to_a
p ("a".."d").slice_when { |a, b| a == "b" }.to_a
p ("a".."d").chunk_while { |a, b| a < "c" }.to_a
p ("a".."d").chunk { |s| s < "c" }.to_a
p ("a"..."d").slice_before("c").to_a
p ("a"..."d").slice_after("b").to_a
p ("a"..."d").slice_when { |a, b| a == "a" }.to_a
p ("a"..."d").chunk_while { |a, b| a < "b" }.to_a
p ("aa".."ad").slice_before("ac").to_a
p ("aa".."ad").slice_after("ab").to_a
p ("aa".."ad").slice_when { |a, b| a == "ab" }.to_a
p ("aa".."ad").chunk_while { |a, b| a < "ac" }.to_a
p ("d".."a").slice_after("b").to_a
p (:a..:d).slice_before(:c).to_a
p (:a..:d).slice_after(:b).to_a
p (:a..:d).slice_when { |a, b| a == :b }.to_a
p (:a..:d).chunk_while { |a, b| a < :c }.to_a

# Struct, multi-value yields, and nil/false elements.
s = Rec.new(1, 2, 3)
p s.slice_after(2).to_a
p s.slice_before(2).to_a
p s.slice_when { |x, y| x == 2 }.to_a
p s.chunk_while { |x, y| x < 2 }.to_a
p MultiYield.new.slice_after { |a, b| b == 4 }.to_a
p MultiYield.new.slice_before([3, 4]).to_a
p MultiYield.new.slice_when { |x, y| x[0] == 3 }.to_a
p MultiYield.new.chunk_while { |x, y| x[0] < 3 }.to_a
p [nil, false, 1, nil, 2].slice_before { |x| x.nil? }.to_a
p [nil, false, 1, nil, 2].slice_after { |x| x.nil? }.to_a
p [nil, false, 1, nil].slice_when { |a, b| a.nil? }.to_a
p [nil, false, 1, nil].chunk_while { |a, b| !a.nil? }.to_a

# Bounded String and Symbol ranges stream without materializing the full range.
p ("a".."zzzzzz").slice_after("c").first(1)
p ("a"..."zzzzzz").slice_before("c").first(1)
p ("a".."zzzzzz").slice_when { |a, b| a == "b" }.first(1)
p ("a".."zzzzzz").chunk_while { |a, b| a < "c" }.first(1)
p (:a..:zzzzzz).slice_after(:c).first(1)
p ("z".."a").slice_after("m").to_a
p ("a".."a").slice_after("a").to_a
p ("a"..."a").slice_after("a").to_a
p ("a".."aa").slice_before("y").to_a
p ("z".."ab").slice_after("aa").to_a

# Overriding Array#size before or after creating slice Enumerators preserves
# lazy evaluation and single-value packing.
e_after = [1, 2, 3].slice_after(2)
e_before = [1, 2, 3].slice_before(2)
e_when = [1, 2, 3].slice_when { |a, b| a == 2 }
e_while = [1, 2, 3].chunk_while { |a, b| a < 2 }

class Array
  alias orig_size size
  def size
    orig_size
  end
end

p InfEnum.new.slice_after(3).first(1)
p InfEnum.new.slice_before(3).first(1)
p InfEnum.new.slice_after { |x| x % 2 == 0 }.first(2)
p InfEnum.new.slice_before { |x| x % 2 == 1 }.first(2)
p InfEnum.new.slice_when { |a, b| a % 2 == 0 }.first(2)
p InfEnum.new.chunk_while { |a, b| a % 2 != 0 }.first(2)

class Array
  def size
    2
  end
end

p e_after.to_a
p e_before.to_a
p e_when.to_a
p e_while.to_a
p [1, 2, 3].slice_after(2).to_a
p [1, 2, 3].slice_before(2).to_a
p [1, 2, 3].slice_when { |a, b| a == 2 }.to_a
p [1, 2, 3].chunk_while { |a, b| a < 2 }.to_a
p InfEnum.new.slice_after { |x| x % 2 == 0 }.first(2)
p InfEnum.new.slice_before { |x| x % 3 == 0 }.first(2)
p MultiYield.new.slice_after { |a, b| b == 4 }.to_a
p({ a: 1, b: 2, c: 3 }.slice_after { |k, v| v == 2 }.to_a)

class Array
  alias size orig_size
end
