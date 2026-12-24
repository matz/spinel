# Psych.dump writes a collection it meets again as an alias of the first:
# `&1` where it stands first and `*1` after, numbered in the order the second
# visits come. An equal but separate collection, and a String, are written
# out each time. Psych.safe_dump raises BadAlias unless aliases are permitted.
require "psych"

defaults = { "adapter" => "pg", "pool" => 5 }
puts Psych.dump({ "dev" => defaults, "test" => defaults })

ints = [1, 2]
puts Psych.dump([ints, ints, [1, 2]])
names = ["a", "b"]
puts Psych.dump({ "x" => names, "y" => { "z" => names } })
empty = []
none = {}
puts Psych.dump([empty, none, none, empty])
text = +"same"
puts Psych.dump([text, text])

inner = ["i"]
outer = [inner]
puts Psych.dump([outer, inner, outer])

list = [1]
list << list
puts Psych.dump(list)
tree = { "name" => "root" }
tree["self"] = tree
puts tree.to_yaml

back = Psych.load(Psych.dump({ "a" => defaults, "b" => defaults }), aliases: true)
p back["a"].equal?(back["b"])

def try
  puts yield
rescue Psych::Exception => e
  puts "#{e.class}: #{e.message}"
end

try { Psych.safe_dump([ints, ints]) }
try { Psych.safe_dump([ints, ints], aliases: true) }
try { Psych.safe_dump([[1], [1]]) }
try { Psych.safe_dump(list) }
try { Psych.safe_dump({ "r" => 1..2 }) }
