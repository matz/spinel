# A builtin method that does not read a block ignores the one of the call
$ran = 0
def blk = proc { $ran += 1 }
p "a".to_s(&blk), 1.succ(&blk), [1, nil].compact(&blk), { a: 1 }.keys(&blk), { a: nil }.compact(&blk)
p Time.at(0).utc.year { 1 }, Time.at(0).utc.min { 1 }, 1.5.floor { 1 }, :a.to_s { 1 }, nil.to_a { 1 }, 3r.numerator { 1 }, 2i.real { 1 }
p [1, 2].join("-") { 1 }, [[1, 2]].dig(0, 1) { 1 }, [3, 1].reverse { 1 }, "a".center(3) { 1 }, "a".hash == "a".hash { 1 }
p Integer.sqrt(9) { 1 }, Math.sqrt(4.0) { 1 }, File.basename("a/b") { 1 }, File.exist?("/") { 1 }, Process.pid == Process.pid { 1 }
p Mutex.new.locked? { 1 }, /a/.source { 1 }, /(.)/.match("a").captures { 1 }, "a".method(:size).arity { 1 }, "a".is_a?(String) { 1 }
class String
  def to_s(*a, **k, &b) = super
end
p "a".hash == "a".hash { 1 }
class Sub < Array; end
p Sub.new([1, 2]).reverse { 1 }, Class.new.new.frozen? { 1 }
p $ran
# those that read it
p [1, 2].count { |x| x > 1 }, [1, 2].count(1) { 1 }, "ab".each_char { $ran += 1 }, { a: 1 }.any? { |k, v| v == 1 }, [3, 1].sum { |x| x * 2 }
p $ran
begin
  1.nope { 1 }
rescue NoMethodError => e
  p e.message
end
