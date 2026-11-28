# prepend and concat with a block (which CRuby ignores) or a block-pass operand,
# on an Array or String held in a local the program also writes another value
# (so boxed): the Array, as on a typed one. The boxed arm took no call with a
# block and raised NoMethodError.
a = [1]
a = true if ARGV.size > 99
p a.prepend { }
p a.concat { }
p a.prepend(0)
s = +"b"
s = 1 if ARGV.size > 99
p s.prepend { }
p s.concat { }
o = Object.new
def o.to_proc = proc { }
p a.prepend(&o)
p a.concat(&o)
