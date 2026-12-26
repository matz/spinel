# A builtin class with no id of its own (Random, IO::Buffer) is known by its name. Its object_id is the name's, whether
# or not two writings of the name are one string: here one of them is made as the program runs.
a = Random.new(3).class
b = [Random.new(1), 1][ARGV.size].class
c = Object.const_get(["Ran", "dom"][ARGV.size, 2].join)
p a.object_id == b.object_id, a.object_id == c.object_id, b.object_id == c.object_id
p [a, 1][ARGV.size].object_id == c.object_id, a.object_id == Random.object_id
p a.object_id == a.object_id, a.object_id != String.object_id, a.object_id != File.object_id
p a.object_id.is_a?(Integer), a.object_id > 0
p a.equal?(c), { a => 1 }[c]
