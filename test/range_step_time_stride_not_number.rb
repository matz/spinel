# Range#step with a stride that is no number, on a Range of Times or a
# boxed receiver that may be one: Time#+'s TypeError naming the class
[-> { (1..3).step(([])) { } }, -> { ("a".."c").step(((ARGV.size < 100 ? ({}) : nil))) { } },
 -> { (1.0..2.0).step(([])) { } }, -> { (unless ARGV.any? then 1..3 end).step(Array.new) { } },
 -> { ("a".."c").step(Array.new) { } }, -> { (1.0..2.0).step(Hash.new) { } }].each do |f|
  f.call
rescue TypeError, ArgumentError => e
  p [e.class, e.message]
end
t = Time.at(0)
r = (ARGV.size < 100 ? t..t + 3 : 1..2)
for s in [[], {}, "x", nil, true, :a]
  begin
    r.step(s) { }
  rescue TypeError => e
    p e.message
  end
end
tr = t..t + 2
[[], nil, true, "s"].each { |x| begin; tr.step(x) { }; rescue TypeError => e; p e.message; end }
begin; tr.step(nil) { }; rescue TypeError => e; p e.message; end
begin; tr.step(false) { }; rescue TypeError => e; p e.message; end
begin; tr.step([]) { }; rescue TypeError => e; p e.message; end
n = 0
tr.step(1) { n += 1 }
p n
