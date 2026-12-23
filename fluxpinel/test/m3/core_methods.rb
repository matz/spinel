# Hash#rehash
k = [1, 2]
h = { k => :ok }
k << 3
p [h[k], h.rehash.equal?(h), h[k]]

begin
  { a: 1 }.freeze.rehash
rescue FrozenError => e
  puts "rehash_frozen: #{e.class}"
end

# Hash#to_proc and &hash
m = { a: 10, b: 20 }
pr = m.to_proc
p [pr.class, pr.arity, pr.lambda?, pr.parameters, pr.call(:a), pr.call(:missing)]
p [:a, :b, :c].map(&m)
m.default = 99
p [pr.call(:missing), [:a, :missing].map(&m)]

# Array#fetch_values without block (and with block)
p [10, 20, 30].fetch_values(0, 2, -1)
p [10, 20, 30].fetch_values(0, 5) { |i| i * 100 }
begin
  [10, 20].fetch_values(0, 5)
rescue IndexError => e
  puts "fetch_values_oob: #{e.class}: #{e.message}"
end

# String#bytesplice with Range and Integer forms
s = +"hello world"
p [s.bytesplice(0..4, "HELLO").equal?(s), s]
s2 = +"abcdef"
p s2.bytesplice(1...4, "XYZ012", 1..3)
s3 = +"abcdef"
p s3.bytesplice(2, 2, "1234", 1, 2)
begin
  (+"abc").bytesplice(0, 1, "x", 0)
rescue ArgumentError => e
  puts "bytesplice_arity: #{e.class}: #{e.message}"
end

# String#upto (block, exclusive, break, blockless Enumerator)
a = []
ret = "a".upto("c") { |x| a << x }
p [ret == "a", a]
p "a".upto("c").to_a
p "a".upto("c", true).to_a
p "a".upto("c").size
p "9".upto("11").to_a
p("a".upto("e") { |x| break x if x == "c" })

# Float#numerator
p [1.5.numerator, 1.5.denominator, (-0.25).numerator, 0.0.numerator]

# Enumerable#tally with and without accumulator hash
p [1, 2, 1, 3, 2, 1].tally
acc = { 1 => 10, 4 => 5 }
res = [1, 2, 1].tally(acc)
p [res.equal?(acc), res]
p({ a: 1, b: 2 }.tally({ [:a, 1] => 3 }))
p (1..3).tally({ 2 => 7 })
p ("a".."c").tally({ "a" => 4 })
p (1..3).to_enum.tally({ 1 => 2 })

begin
  [].tally({}.freeze)
rescue FrozenError => e
  puts "tally_frozen: #{e.class}"
end

begin
  [1].tally(123)
rescue TypeError => e
  puts "tally_type: #{e.class}: #{e.message}"
end

# Regexp.linear_time?
p Regexp.linear_time?(/a+/)
p Regexp.linear_time?(/(a)\1/)
p Regexp.linear_time?("a+", Regexp::IGNORECASE)
begin
  Regexp.linear_time?("[")
rescue RegexpError => e
  puts "linear_time_bad: #{e.class}"
end
begin
  Regexp.linear_time?(123)
rescue TypeError => e
  puts "linear_time_type: #{e.class}: #{e.message}"
end

# Hash#to_proc takes the builtin [], with a block ignored
class OwnIndex < Hash
  def [](k) = "own"
end
oi = OwnIndex.new
oi.store(:a, 1)
p [[:a].map(&oi), { a: 2 }.to_proc { :unused }.call(:a)]

# Enumerable#tally argument errors
[[{ 1 => "x" }], [{ 1 => 1.5 }], [nil], [{}, {}]].each do |args|
  [1].tally(*args)
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

[-> { (+"a").bytesplice(0) }, -> { 1.5.numerator(1) }, -> { { a: 1 }.to_proc(1) }].each do |f|
  f.call
rescue ArgumentError => e
  puts e.message
end
