# #size and #length of a String a boxed value holds, 7-bit or not, and the
# values of other classes beside it
vals = ["abc", "héllo", "", :sym, [1, 2], { a: 1 }, "日本語".b, +"x" * 3]
vals.each { |v| p v.size, v.length }
s = +"abc"
items = [s, []]
p items.first.size
s << "é"
p items.first.size
s.replace("日本")
p items.first.size
