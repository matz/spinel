# count, delete, squeeze and tr refuse a String, or a set of characters, whose
# bytes are no valid UTF-8.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

[["cut", "a\xE3"], ["inside", "a\xE3b"], ["valid", "aaあ"], ["empty", ""], ["binary", "aa\xE3".b]].each do |name, s|
  puts "-- #{name}"
  try("count") { s.count("a") }
  try("count two") { s.count("a", "a-z") }
  try("delete") { s.delete("a") }
  try("delete none") { s.delete("z") }
  try("delete two") { s.delete("a", "a-z") }
  try("squeeze") { s.squeeze }
  try("squeeze set") { s.squeeze("a") }
  try("tr") { s.tr("a", "b") }
  try("tr none") { s.tr("z", "b") }
  try("tr to nothing") { s.tr("a", "") }
  try("tr_s") { s.tr_s("a", "b") }
  try("delete!") { s.dup.delete!("a") }
  try("squeeze!") { s.dup.squeeze! }
  try("tr!") { s.dup.tr!("a", "b") }
  try("tr_s!") { s.dup.tr_s!("a", "b") }
end

["aaあ", ""].each do |s|
  puts "-- a broken set on #{s.inspect}"
  try("count") { s.count("\xE3") }
  try("delete") { s.delete("\xE3") }
  try("squeeze") { s.squeeze("\xE3") }
  try("tr from") { s.tr("\xE3", "b") }
  try("tr to") { s.tr("a", "\xE3") }
  try("tr_s to") { s.tr_s("a", "\xE3") }
end

# a value of a type known only at run time
[["a\xE3", 1], [[1, 1], 2]].each do |v, _|
  try("boxed count") { v.count("a") }
  try("boxed delete") { v.delete("a") }
end

# a boxed receiver, a long list of sets, and a set the reader refuses
bx = ["a\xE3", "abcabc", 1]
p (bx[0].count("a", "a-z") rescue $!.message)
p bx[1].count("a-z", "a-y", "a-x", "a-w", "a-v", "a-u", "a-t", "a-s", "a-r", "ab")
p bx[1].delete("a-z", "a-y", "a-x", "a-w", "a-v", "a-u", "a-t", "a-s", "a-r", "ab")
p (bx[1].count("c-a", "a") rescue $!.message)
p (bx[1].delete("a", 1) rescue $!.message)
