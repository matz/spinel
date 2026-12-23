# spinel: gc-stress
# A receiver the index call makes, (f; []), stays rooted while the Range
# key is boxed: the box allocates, and the collection must not free the
# Array before it is indexed.
p (Object.new; [])[0..]
p (Object.new; [1, 2, 3])[1..]
p (Object.new; [1, :a, "s"])[0...2]
p (Object.new; [4, 5])[(1..)]
