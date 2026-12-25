# A store through the value of the pair a Hash's iterator binds
# (`kv[1]["y"] = 3`) widens the Hash that value is, with the index and the
# key written in parentheses too.
u = { a: { b: 1 } }
u.each_with_object((Object.new; [])) { |kv, acc| kv[(Object.new; 1)][("a".dup; "y")] = 3 }
p u
w = { a: { b: 1 } }
w.each { |kv| kv[1]["z"] = 4 }
p w
