# Keyword parameters of a block a builtin runs itself take their defaults
def show(label)
  v = begin
    yield
  rescue => e
    "#{e.class}"
  end
  puts "#{label}: #{v.inspect}"
end

h = {1=>7}
show("hfetch1") { h.fetch(2) { |k: [3]| k } }
show("hfetch2") { h.fetch(2) { |x, k: [3]| [x, k] } }
show("hfetch3") { h.fetch(2) { |k: [3], **o| [k, o] } }
show("hdel1") { {1=>7}.delete(2) { |k: [3]| k } }
show("hdel2") { {1=>7}.delete(2) { |x, k: [3]| [x, k] } }
show("hdel3") { {1=>7}.delete(2) { |k: [3], **o| [k, o] } }
show("hfv1") { h.fetch_values(2) { |k: [3]| k } }
show("hfv2") { h.fetch_values(2) { |x, k: [3]| [x, k] } }
show("hfv3") { h.fetch_values(2) { |k: [3], **o| [k, o] } }
show("hdp1") { Hash.new { |k: [3]| k }[5] }
show("hdp2") { Hash.new { |hh, x, k: [3]| [x, k] }[5] }
show("hdp3") { Hash.new { |k: [3], **o| [k, o] }[5] }
a = [10, 20]
show("afetch1") { a.fetch(5) { |k: [3]| k } }
show("afetch2") { a.fetch(5) { |x, k: [3]| [x, k] } }
show("afetch3") { a.fetch(5) { |k: [3], **o| [k, o] } }
show("adel1") { [1].delete(2) { |k: [3]| k } }
show("adel2") { [1].delete(2) { |x, k: [3]| [x, k] } }
show("adel3") { [1].delete(2) { |k: [3], **o| [k, o] } }
show("aidx1") { a.index { |k: [3]| k == [3] } }
show("aidx2") { a.index { |x, k: [3]| x == 20 && k == [3] } }
show("aidx3") { a.index { |k: [3], **o| k == [3] && o == {} } }
show("afill1") { [1, 2].fill { |k: [3]| k } }
show("afill2") { [1, 2].fill { |x, k: [3]| [x, k] } }
show("afill3") { [1, 2].fill { |k: [3], **o| [k, o] } }
show("anew1") { Array.new(2) { |k: [3]| k } }
show("anew2") { Array.new(2) { |x, k: [3]| [x, k] } }
show("anew3") { Array.new(2) { |k: [3], **o| [k, o] } }
show("times1") { r = []; 2.times { |k: [3]| r << k }; r }
show("times2") { r = []; 2.times { |x, k: [3]| r << [x, k] }; r }
show("times3") { r = []; 2.times { |k: [3], **o| r << [k, o] }; r }
show("upto1") { r = []; 1.upto(2) { |k: [3]| r << k }; r }
show("upto2") { r = []; 1.upto(2) { |x, k: [3]| r << [x, k] }; r }
show("upto3") { r = []; 1.upto(2) { |k: [3], **o| r << [k, o] }; r }
show("step1") { r = []; 1.step(3, 2) { |k: [3]| r << k }; r }
show("step2") { r = []; 1.step(3, 2) { |x, k: [3]| r << [x, k] }; r }
show("step3") { r = []; 1.step(3, 2) { |k: [3], **o| r << [k, o] }; r }
show("gsub1") { "ab".gsub(/a/) { |k: "z"| k } }
show("gsub2") { "ab".gsub(/a/) { |x, k: "z"| x + k } }
show("gsub3") { "ab".gsub(/a/) { |k: "z", **o| k + o.size.to_s } }
show("each_char1") { r = []; "ab".each_char { |k: [3]| r << k }; r }
show("each_char2") { r = []; "ab".each_char { |x, k: [3]| r << [x, k] }; r }
show("each_char3") { r = []; "ab".each_char { |k: [3], **o| r << [k, o] }; r }
S = Struct.new(:p, :q)
show("struct1") { r = []; S.new(1, 2).each { |k: [3]| r << k }; r }
show("struct2") { r = []; S.new(1, 2).each { |x, k: [3]| r << [x, k] }; r }
show("struct3") { r = []; S.new(1, 2).each { |k: [3], **o| r << [k, o] }; r }
show("each1") { r = []; [1, 2].each { |k: [3]| r << k }; r }
show("map2") { [1, 2].map { |x, k: [3]| [x, k] } }
show("hsel3") { {1=>2}.select { |k: [3], **o| k == [3] } }
show("heach2") { r = []; {1=>2}.each { |x, k: [3]| r << [x, k] }; r }
show("sub1") { "ab".sub(/a/) { |k: "z"| k } }
show("sub2") { "ab".sub("a") { |x, k: "z"| x + k } }
show("gsubb3") { s = +"ab"; s.gsub!(/a/) { |k: "z", **o| k + o.size.to_s }; s }
show("subb1") { s = +"ab"; s.sub!(/b/) { |k: "q"| k }; s }
show("gsubs1") { "aba".gsub("a") { |k: "z"| k } }
show("scan1") { r = []; "ab".scan(/./) { |k: 1| r << k }; r }
show("sfetch1") { %w[a b].fetch(9) { |k: "d"| k } }
show("sfetch2") { %w[a b].fetch(9) { |x, k: "d"| x.to_s + k } }
show("sdel1") { %w[a b].delete("q") { |k: "d"| k } }
show("ffetch1") { [1.5].fetch(9) { |k: 2.5| k } }
show("hsfetch1") { {"a"=>1}.fetch("b") { |k: 4| k } }
show("hsfetch2") { {"a"=>1}.fetch("b") { |x, k: 4| [x, k] } }
show("hsdel1") { {"a"=>1}.delete("b") { |k: 4| k } }
show("hnfetch1") { {1=>nil}.fetch(2) { |k: 4| k } }
show("hpfetch1") { {1=>"x", "y"=>2}.fetch(:z) { |k: 4| k } }
show("hpdel2") { {1=>"x", "y"=>2}.delete(:z) { |x, k: 4| [x, k] } }
show("used") { h = {1=>7}; h.fetch(2) { |x, k: (x * 10)| k } }
show("scan2") { r = []; "ab".scan(/./) { |x, k: 1| r << [x, k] }; r }
show("scan3") { r = []; "ab".scan(/./) { |k: 1, **o| r << [k, o] }; r }
show("scan4") { r = []; x = "ab".scan(/(.)/) { |k: 1| r << k }; [x, r] }
show("scan5") { r = []; "ab".scan("a") { |k: 1| r << k }; r }
