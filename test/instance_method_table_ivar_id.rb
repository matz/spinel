# A table-backed store publishes only after the value finishes evaluating.
class First; end
class Second; end
def read(k)
  k.instance_method("@table_slot_xyz").bind_call(nil)
rescue NameError => e
  p e.name
  42
end
k = ARGV.empty? ? First : Second
ary = []
name = ARGV[1] || "@table_slot_xyz"
p ary.instance_variable_set(name, read(k))
read(k)
p ary.instance_variable_get(name)
