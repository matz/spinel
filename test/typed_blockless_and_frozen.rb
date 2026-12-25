# The size of a Set's blockless map!, keep_if, select!, reject!, classify
# and divide, and of a Struct's blockless map and select; sub! and gsub!
# on a frozen String raise FrozenError before the block runs or the
# Enumerator is made; a Float's % and divmod by an Array's element.
s = Set[1, 2, 3]
%i[map! collect! keep_if delete_if select! filter! reject! classify divide].each do |m|
  print m, " ", s.send(m).size.inspect, "\n"
end
P = Struct.new(:a, :b)
t = P.new(1, 2)
p t.map.size
p t.select.size

x = "hello".freeze
[-> { x.gsub!(/l/) { |v| break v } }, -> { x.gsub!(/l/) }, -> { x.sub!(/l/) { |v| break v } },
 -> { x.sub!(/z/) { |v| v } }].each do |f|
  p f.call
rescue => e
  p e.class
end
y = +"hello"
p y.gsub!(/l/) { |v| break v }
p y.sub!(/h/) { "j" }
p y

aa = [1]
p 2.75.divmod(aa[0])
p 2.75 % aa[0]
p 2.5.modulo(aa[0])
p 2.75.divmod(*aa)
begin
  p 2.75 % aa[5]
rescue => e
  p e
end

# a blockless search on an Enumerator: an Enumerator of no size over it
en = [3, 1, 2].each
p en.find
p en.detect.size
p en.find.each { _1 < 3 }
p en.take_while.each { _1 > 2 }
p (1..Float::INFINITY).each.find.each { _1 > 4 }
