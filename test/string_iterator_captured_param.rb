# A boxed String yields Strings, but a nested block can replace its
# parameter with something else. Keep both paths in the same slot.
c = Hash.new do |h, k|
  k.each_char { |ch| ARGV.each { ch = 1.0 }; p ch }
  k.each_line { |line| [1].each { line = :tag }; p line }
  k.split("b") { |piece| [1].each { piece = 1.0 }; p piece }
  0
end
p c["ab"]

"ab".split("b") { |piece| [1].each { piece = :tag }; p piece }
