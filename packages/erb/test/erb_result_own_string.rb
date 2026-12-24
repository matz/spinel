# ERB#result answers a new String each time, and a template changed after
# ERB.new renders as it was.
require "erb"
page = +"abc"
erb = ERB.new(page)
first = erb.result
first << "!"
p first, page, erb.result
page << "xyz"
p erb.result
head = +"a<%= x %>"
erb = ERB.new(head)
head.replace("gone")
p erb.result_with_hash(x: 1)
fixed = ERB.new("plain")
r = fixed.result
p r.frozen?
r << "."
p r, fixed.result
