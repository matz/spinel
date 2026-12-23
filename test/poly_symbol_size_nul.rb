# Symbol#size and #length of a boxed Symbol count the name's characters,
# past a NUL byte and over multibyte characters, as they do for a Symbol
# held in a typed local.
a = :"a\0b"
a = [1, a].last
p a.size
p a.length
e = [2, :"x\0é"].last
p e.size
p e.length
p [:"\0", 3].first.size
p [:ok, 4].first.size
