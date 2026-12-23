# A valid setter name gets its ID before the frozen receiver rejects the store.
class First; end
class Second; end
def read(k)
  k.instance_method("@late_slot_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end
def computed(k)
  k.instance_method("@computed_slot_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end
k = ARGV.empty? ? First : Second
read(k)
begin
  1.instance_variable_set("@late_slot_xyz", 1)
rescue FrozenError
  p :frozen
end
read(k)
computed(k)
begin
  name = ARGV[1] || "@computed_slot_xyz"
  1.instance_variable_set(name, 2)
rescue FrozenError
  p :frozen
end
computed(k)
