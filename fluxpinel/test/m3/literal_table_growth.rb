def first = "n\0ul"
def second = "n\0ul"
ids = [first.object_id, "".object_id, "日本".object_id]
GC.start
source = (1..600).map { |i| %Q{"literal #{i}"} }.join(",")
items = eval("[#{source}]")
GC.start
p ids == [second.object_id, "".object_id, "日本".object_id]
p first.equal?(second), first.bytes, first.equal?("n\0ux")
p items.first.equal?("literal 1"), items.last.equal?("literal 600")
p items[300].equal?(-String.new("literal 301"))
