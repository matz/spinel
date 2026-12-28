# Each side of a chained push on a mixed Array may allocate: neither loses the other's value
def str(n) = "s" * n
def t(name)
  puts "#{name}: #{yield.inspect}"
end
class Holder
  attr_reader :list
  def initialize = @list = [1, "a"]
end
t("last match") { r = [1, "a"]; 3.times { "hello" =~ /l(.)/; r << $~.begin(0) << $1 }; r }
t("size and match") { r = [1, "a"]; 3.times { "hello" =~ /l(.)/; r << $~[0].size << $1 }; r }
t("strings") { r = [1, "a"]; 3.times { |i| r << str(i + 1) << str(i + 2) }; r }
t("three") { r = [1, "a"]; 3.times { |i| r << str(i + 1) << i << "#{i}x" }; r }
t("floats") { r = [1, "a"]; 3.times { |i| r << i * 1.5 << [i, str(i)] }; r }
t("push") { r = [1, "a"]; 3.times { |i| r.push(str(i)).push("#{i}y", [i]) }; r }
t("append") { r = [1, "a"]; 3.times { |i| r.append(str(i)) << { i => str(i) } }; r }
t("strings only") { r = ["a"]; 3.times { |i| r << str(i + 1) << "#{i}z" }; r }
t("arrays only") { r = [[1]]; 3.times { |i| r << [i] << [i, i] }; r }
t("ivar") { h = Holder.new; 3.times { |i| h.list << str(i) << "#{i}w" }; h.list }
t("fresh receiver") { r = nil; 3.times { |i| r = ([i, "b"] << str(i) << "#{i}v") }; r }
t("value used") { r = [1, "a"]; 3.times { |i| x = (r << str(i) << "#{i}u"); x << i }; r }
t("ranges") { r = [1, "a"]; 3.times { |i| r << (i..i + 2) << str(i) }; r }
t("symbols") { r = [1, "a"]; 3.times { |i| r << :"k#{i}" << str(i) }; r }
t("before and after") { r = [1, "a"]; 2.times { "a-b" =~ /-/; r << $~.end(0) << $` << $' }; r }
