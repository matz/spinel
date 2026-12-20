# The element and index a pair enumerator over a Range hands a block keep
# their own values, where a block inside may write another type into them.

p (1..2).each.each_with_index.map { |x, i| ARGV.each { i = 1.5 }; x * i }
p (1..2).each.with_index.map { |x, i| ARGV.each { i = "s" }; [x, i] }
p (1..2).each.each_with_index.map { |x, i| ARGV.each { x = 1.5 }; x * i }
p (1...4).each.each_with_index.map { |x, i| ARGV.each { i = Struct.new(:a).new(1) }; x * i }
p (1..3).each.each_with_index.select { |x, i| ARGV.each { i = 0.5 }; i.even? }
p ("a".."c").each.each_with_index.map { |s, i| ARGV.each { i = nil }; s * (i + 1) }
p (1..3).each.each_with_index.map { |x, i| x * i }
