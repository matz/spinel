# A Method of an empty Hash literal given as a block: the literal is a Hash
# there too, not nil.
p ["a", :b].map(&{}.method(:[]))
p ["a", :b].map(&{}.method(:key?))
p ["y"].each_with_index(&{}.method(:store))
p [:a, "b"].each_with_index(&({}).method(:store))
p [{ a: 1 }, { "b" => 2 }].map(&{}.method(:merge))
p ["a", nil, 1.5].map(&{}.method(:delete))
p [1, 2].select(&{}.method(:include?))
begin
  [1].map(&{}.method(:fetch))
rescue KeyError => e
  puts e.message
end

# each evaluation makes a new one
2.times { |i| p ["k#{i}"].each_with_index.map(&{}.method(:store)), [{ i => 0 }].map(&{}.method(:update)) }
m = {}.method(:store)
["y", :z].each_with_index(&m)
p m.receiver
