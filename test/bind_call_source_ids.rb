# The parser knows block parameter names even after slot renaming.
# A reflective write introduces its name only once it executes.
class Holder
end
class Missing
end
def query(k)
  k.instance_method("@lookup_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

k = ARGV.empty? ? Missing : Holder
1.times { |late_lookup_xyz| }
begin
  k.instance_method("late_lookup_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

o = Holder.new
query(k)
begin
  o.instance_variable_set("@lookup_xyz", Integer("oops"))
rescue ArgumentError
  query(k)
end
p o.instance_variable_set("@lookup_xyz", 1)
query(k)
