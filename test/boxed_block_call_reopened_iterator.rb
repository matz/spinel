# A block call on a boxed value where the program opens the value's class again with the iterator's name: its method
# runs, and the builtin's for the values of other classes.
require "stringio"
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class String; def each_char; yield :mine; self; end; end
["ab", 3].each { |v| t("c") { r = []; v.each_char { |x| r << x }; r } }
t("t") { r = []; "ab".each_char { |x| r << x }; r }
class Integer; def times; yield :t; self; end; def upto(x); yield :u; end; def step(*a); yield :st; end; end
[3, "a", 2.5].each do |v|
  t("t") { r = []; v.times { |x| r << x }; r }
  t("u") { r = []; v.upto(5) { |x| r << x }; r }
  t("s") { r = []; v.step(5) { |x| r << x; break if r.size > 3 }; r }
end
class Object; def tap; yield :mine; self; end; def then; yield :th; end; end
[[1, 2], {a: 1}, "s", 3, nil].each do |v|
  t("t") { r = []; v.tap { |x| r << x }; r }
  t("h") { v.then { |x| [x] } }
end
class String; def each_char; yield :mine; self; end; def each_line(*a); yield :l; self; end; def each_byte; yield :b; end; end
["ab", StringIO.new("xy\nz"), 3].each { |v| t("c") { r = []; v.each_char { |x| r << x }; r } }
["ab", StringIO.new("xy\nz"), 3].each { |v| t("l") { r = []; v.each_line { |x| r << x }; r } }
["ab", StringIO.new("xy\nz"), 3].each { |v| t("b") { r = []; v.each_byte { |x| r << x }; r } }
class Array; def each_index; yield :i; end; end
[[1, 2], ["a"], {a: 1}].each { |v| t("i") { r = []; v.each_index { |x| r << x }; r } }
