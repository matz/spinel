# String#strip, #lstrip, #rstrip and bang forms with selector arguments
p "xxhelloyy".strip("xy")
p "xxhelloyy".lstrip("xy")
p "xxhelloyy".rstrip("xy")
p "  hello  ".strip("")
p "abchellocba".strip("a-c", "^b")
p "ééhelloéé".strip("é")

class StripSelector
  def to_str
    "xy"
  end
end
p "xxhelloyy".strip(StripSelector.new)

s1 = +"xxhelloyy"
p [s1.strip!("xy"), s1]
s2 = +"xxhelloyy"
p [s2.lstrip!("xy"), s2]
s3 = +"xxhelloyy"
p [s3.rstrip!("xy"), s3]
s4 = +"  hello  "
p [s4.strip!(""), s4]

begin
  "abc".strip(123)
rescue TypeError => e
  puts "strip_type: #{e.class}: #{e.message}"
end

begin
  "abc".freeze.strip!("a")
rescue FrozenError => e
  puts "strip_frozen: #{e.class}"
end

# Range#to_set for finite, endless, beginless, and Float ranges (with and without block)
p (1..3).to_set.to_a.sort
p (1..3).to_set { |x| x * 10 }.to_a.sort
p ("a".."c").to_set.to_a.sort
p ("a".."c").to_set { |x| x.upcase }.to_a.sort
p (:a..:c).to_set.to_a.sort

ranges = [
  ["int_endless", 1..],
  ["int_beginless", ..3],
  ["nil_nil", nil..nil],
  ["flt_finite", 1.0..3.0],
  ["flt_endless", 1.0..],
  ["flt_beginless", ..3.0],
  ["str_endless", "a"..],
  ["str_beginless", .."c"],
  ["sym_endless", :a..],
  ["sym_beginless", ..:c],
  ["time_endless", Time.utc(2026, 1, 1)..],
]
ranges.each do |label, rng|
  begin
    rng.to_set
    puts "#{label}: ok"
  rescue Exception => e
    puts "#{label}: #{e.class}: #{e.message}"
  end
end

begin
  (1..).to_set { |x| x }
rescue Exception => e
  puts "typed_int_endless_blk: #{e.class}: #{e.message}"
end

begin
  (1.0..).to_set
rescue Exception => e
  puts "typed_flt_endless: #{e.class}: #{e.message}"
end

# IO.select with Float::INFINITY, negative, NaN, and non-numeric timeouts
r, w = IO.pipe
w.write("x")
res = IO.select([r], nil, nil, Float::INFINITY)
p res.map(&:length)

r2, w2 = IO.pipe
t = Thread.new do
  sleep 0.02
  w2.write("y")
end
res2 = IO.select([r2], nil, nil, Float::INFINITY)
p res2.map(&:length)
t.join
r2.close
w2.close

[-1, -0.5, -Float::INFINITY, Float::NAN, "bad"].each do |tm|
  begin
    IO.select([r], nil, nil, tm)
    puts "select #{tm}: ok"
  rescue Exception => e
    puts "select #{tm}: #{e.class}: #{e.message}"
  end
end

begin
  IO.select([r], nil, nil, -1)
rescue Exception => e
  puts "select_lit_neg: #{e.class}: #{e.message}"
end

begin
  IO.select([r], nil, nil, Float::NAN)
rescue Exception => e
  puts "select_lit_nan: #{e.class}: #{e.message}"
end

r.close
w.close
# An Integer past the C long is a RangeError, not no timeout, and the first
# argument is evaluated before a bad timeout raises
r3, w3 = IO.pipe
w3.write("x")
[10**400, -10**400, 2**70].each do |tm|
  IO.select([r3], nil, nil, tm)
  puts "bigint select: ok"
rescue RangeError => e
  puts "bigint select: #{e.class}: #{e.message}"
end
big_tm = 10**400
begin
  IO.select([r3], nil, nil, big_tm)
rescue RangeError => e
  puts "bigint local select: #{e.message}"
end
def reads_for_select(r, log)
  log << :reads
  [r]
end
select_log = []
begin
  IO.select(reads_for_select(r3, select_log), nil, nil, -1)
rescue ArgumentError => e
  puts "select order: #{e.class} #{select_log.inspect}"
end
# Set conversion of an Enumerable that answers is_a?(Range), and of a Range
# whose endpoint answers nil? with true
class SetEnumIsA
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def is_a?(k) = k == Range || super
end
p SetEnumIsA.new.to_set.to_a.sort
class SetNilEnd
  def nil?; true; end
  def <=>(o) = 0
  def succ = self
end
p (SetNilEnd.new..SetNilEnd.new).to_set.size
