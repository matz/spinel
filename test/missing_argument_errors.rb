# Exceptions CRuby raises for arguments these methods used to accept
def t
  p yield
rescue => e
  p [e.class, e.message]
end
t { "a b".split("\xff") }
t { "".split("\xff") }
t { "a b".split("\xff", 2) }
t { "a b".split("\xff", 1) }
t { "a b".split("\xff", -1) }
t { "a b".split("\xff", 0) }
t { "a b".split("\xff".b) }
t { "a\xffb".b.split("\xff".b) }
t { r = []; "a b".split("\xff") { |x| r << x }; r }
t { "\xffa".split("a") }
t { Encoding.find(:"utf-8") }
t { Encoding.find(nil) }
t { x = [:utf_8, "utf-8"][ARGV.size]; Encoding.find(x) }
t { Fiber.new(storage: {life: 43}.freeze) { 1 } }
t { Fiber.new(storage: {life: 43}) { 1 }.alive? }
t { Fiber.new(storage: {}.freeze) { 1 } }
t { Fiber.new(storage: {"a" => 1}.freeze) { 1 } }
t { $stdout = nil }
t { $stderr = nil }
t { x = [nil, 1][ARGV.size]; $stdout = x }
t { Time.local(nil) }
t { Time.new(nil).year == Time.now.year }
t { Time.gm(nil) }
t { Time.new(nil, 1) }
t { Time.local(2000, nil).month }
t { x = [nil, 1][ARGV.size]; Time.local(x) }
puts "end"
require "stringio"
old = $stdout
$stdout = StringIO.new
puts "hidden"
s = $stdout.string
$stdout = old
p s
begin; $stdout = nil; rescue TypeError; p $!.message; end
p $stdout == old
t { 1.upto(nil).size }
t { 1.downto(:a).size }
t { 1.upto(3).size }
t { ("a"..).reverse_each.next }
t { ("a"..).reverse_each.size }
t { ("a".."c").reverse_each.next }
t { 1.step(5, 1, to: 5) { break } }
t { 1.step(5, 1, by: 5) { break } }
t { 1.step(5, by: 2, to: 3) { } }
t { 1.0.step(5, 1, by: 2) { } }
t { 1.step(5, 1, to: 5) }
t { 1.step(5, by: 2) { |x| p x } }
t { 1.step(by: 2, to: 4) { |x| p x } }
# (what is built on such an Enumerator raises when its size is asked, not when it is made)
def msg
  p yield
rescue ArgumentError, TypeError, RuntimeError => e
  puts "#{e.class}: #{e.message}"
end
m = 1.upto(nil).map
s = 1.upto(nil).select
msg { m.size }
msg { s.size }
msg { 1.upto(nil).map.select.size }
msg { 1.upto(3).map.size }
p ("a"..).reverse_each
msg { ("a"..).reverse_each.size }
msg { 1.step(5, to: 3, wat: 2) { } }
msg { 1.step(raise("pos"), to: puts("kw")) { } }
msg { 1.step((puts "pos"; 5), to: (puts "kw"; 3)) { } }
msg { Time.new(nil, precision: (puts "precision"; 3)) }
msg { Time.new(nil, (puts "month"; 1), precision: (puts "precision"; 3)) }
msg { Time.new((puts "year"; nil), (puts "month"; 1), (puts "day"; 2)) }
msg { Time.local((puts "year"; nil), (puts "month"; 1)) }
msg { Time.new((puts "year"; nil), (puts "month"; 1), in: (puts "in"; "UTC")) }
msg { 1.step(1, 2, by: 3, foo: 4) { } }
msg { 1.step(1, 2, foo: 4) { } }
msg { 1.step(1, 2, to: 3, foo: 4, bar: 5) { } }
msg { 1.step(1, 2, by: (puts "by"; 3), foo: (puts "foo"; 4)) }
msg { 1.0.step(1, 2, by: 3, foo: 4) { } }
