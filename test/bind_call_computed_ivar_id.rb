class Holder
end
class Missing
end
def read(k)
  k.instance_method("@name_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end
def other(k)
  k.instance_method("@other_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end
k = ARGV.empty? ? Missing : Holder
o = Holder.new
n = ARGV[0] || "@name_xyz"
read(k)
begin
  o.instance_variable_set(n, Integer("not a number"))
rescue ArgumentError
  read(k)
end
o.instance_variable_set(n, 1)
read(k)
other(k)
o.freeze
begin
  [o, "other"].first.instance_variable_set(ARGV[1] || "@other_xyz", 2)
rescue FrozenError
  other(k)
end
