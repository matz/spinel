# A class setter interns the name on entry, even if the store fails.
class Holder
end
class Missing
end
def read(k)
  k.instance_method("@name_xyz").bind_call(nil)
rescue NameError => e
  p e.name
  42
end
def other(k)
  k.instance_method("@other_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

k = ARGV.empty? ? Missing : Holder
read(k)
begin
  Holder.instance_variable_set("@name_xyz", Integer("bad"))
rescue ArgumentError
  read(k)
end
p Holder.instance_variable_set("@name_xyz", read(k))
read(k)
p Holder.instance_variable_get("@name_xyz")
Holder.freeze
other(k)
begin
  Holder.instance_variable_set("@other_xyz", 1)
rescue FrozenError
  other(k)
end
