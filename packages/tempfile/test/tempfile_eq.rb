# Tempfile delegates ==, !=, eql?, and hash to its underlying File,
# matching CRuby's DelegateClass(File).
require "tempfile"

tf1 = Tempfile.new("eq_a")
tf2 = Tempfile.new("eq_b")
f1 = tf1.to_io

p tf1 == tf1
p tf1 == f1
p f1 == tf1
p tf1 == tf2
p tf1 != tf1
p tf1 != f1
p tf1 != tf2
p tf1.eql?(tf1)
p tf1.eql?(f1)
p f1.eql?(tf1)
p tf1.eql?(tf2)
p tf1.equal?(f1)
p tf1.equal?(tf1)
p tf1.hash == f1.hash

tf1.close
r = tf1.open
p tf1 == r
p tf1 != r
p tf1.eql?(r)
p tf1.hash == r.hash
p tf1 == f1
p tf1.eql?(f1)

tf1.close!
p tf1 == tf1
p tf1 == r
p tf1.eql?(r)
tf2.close!
