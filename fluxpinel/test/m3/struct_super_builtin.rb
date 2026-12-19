def t(l); r = yield; puts "#{l}: #{r.inspect}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message[0,60]}"; end
class S1 < Struct.new(:a, :b)
  include Enumerable
  def each(&b); super; end
end
class S2 < Struct.new(:a, :b)
  def each(&b); puts "each"; super(&b); end
  def each_pair(&b); super; end
  def select(&b); super; end
  def filter(&b); super; end
  def to_a; super; end
  def to_h(&b); super; end
  def values_at(*i); super; end
  def dig(*k); super; end
  def size; super; end
  def ==(o); super; end
  def [](k); super; end
  def inspect; "I" + super; end
end
class S3 < Struct.new(:a, :b)
  include Enumerable
  def each; return to_enum(:each) unless block_given?; super { |x| yield x * 10 }; end
end
class S4 < Struct.new(:a, :b)
  def each(&b); return enum_for(:each) unless b; super; end
end
class S5 < Struct.new(:a, :b)
  include Enumerable
  def map(&b); super; end
  def select(&b); super; end
  def first(*a); super; end
end
class S6 < Struct.new(:a, :b)
  def each(&b); super; end
end
s = S1.new(1, 2)
t("s1.each") { r = []; s.each { |x| r << x }; r }
t("s1.map") { s.map { |x| x + 1 } }
t("s1.to_a") { s.to_a }
t("s1.min") { s.min }
t("s1.each ret") { s.each { }.equal?(s) }
s = S2.new(1, 2)
t("s2.each") { r = []; s.each { |x| r << x }; r }
t("s2.each_pair") { r = []; s.each_pair { |k, v| r << [k, v] }; r }
t("s2.select") { s.select(&:odd?) }
t("s2.filter") { s.filter(&:even?) }
t("s2.to_a") { s.to_a }
t("s2.to_h") { s.to_h }
t("s2.to_h blk") { s.to_h { |k, v| [k.to_s, v] } }
t("s2.values_at") { s.values_at(0, 1) }
t("s2.dig") { s.dig(:a) }
t("s2.size") { s.size }
t("s2.==") { s == S2.new(1, 2) }
t("s2.[]") { s[:b] }
t("s2.inspect") { s.inspect }
t("s3.each") { r = []; S3.new(1, 2).each { |x| r << x }; r }
t("s3.map") { S3.new(1, 2).map { |x| x } }
t("s4.each") { r = []; S4.new(1, 2).each { |x| r << x }; r }
t("s4.each enum") { S4.new(1, 2).each.to_a }
t("s5.map") { S5.new(1, 2).map { |x| x * 2 } }
t("s5.select") { S5.new(1, 2).select(&:odd?) }
t("s5.first") { S5.new(1, 2).first }
t("s6.each") { r = []; S6.new(3, 4).each { |x| r << x }; r }
class MyA < Array; def each(&b); super; end; end
class MyH < Hash; def each(&b); super; end; end
t("myA") { r = []; MyA.new([1, 2]).each { |x| r << x }; r }
t("myH") { r = []; h = MyH.new; h[:a] = 1; h.each { |k, v| r << [k, v] }; r }
class MyR; include Enumerable; def each(&b); [1, 2].each(&b); end; end
t("plain") { MyR.new.map { |x| x } }
class Sd < Set; def each(&b); super; end; end
t("set") { r = []; Sd.new([1, 2]).each { |x| r << x }; r }
DE = Data.define(:a, :b)
class DE2 < DE
  include Enumerable
  def each; yield 1; yield 2; end
  def to_h = super
  def members = super
end
begin
  DE2.new(1, 2).to_h
rescue TypeError => e
  puts "data enum to_h: #{e.class}"
end
t("data enum members") { DE2.new(1, 2).members }
t("data enum map") { DE2.new(1, 2).map { |x| x + 1 } }
class DE3 < DE
  def to_h = super
  def deconstruct_keys(k) = super
end
t("data to_h") { DE3.new(1, 2).to_h }
t("data deconstruct_keys") { DE3.new(1, 2).deconstruct_keys(nil) }
