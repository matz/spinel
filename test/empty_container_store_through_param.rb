# An empty [] or {} stored by index through a parameter widens the
# caller's Array as a push of it does: it is a container, though it has
# no type yet.

# a parameter one caller types
def put_list(c)
  c[0] = []
end
names = %w[p q r]
put_list(names)
p names

# a parameter callers disagree on (boxed)
def put_table(c)
  c[1] = {}
end
words = %w[x y]
put_table(words)
counts = {"k" => 1}
put_table(counts)
p words, counts

def put_either(c)
  c[0] = []
end
letters = %w[a b c]
put_either(letters)
seeded = {"seed" => 1}
put_either(seeded)
p letters, seeded

# a Hash parameter's value
def put_key(h)
  h["k"] = []
end
scores = {"a" => 1}
put_key(scores)
p scores

def put_slot(c)
  c[0] = {}
end
tags = %w[x y]
put_slot(tags)
p tags, tags.size
