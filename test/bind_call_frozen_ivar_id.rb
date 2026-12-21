# A frozen receiver rejects a write after its arguments and name conversion.
class Holder
end
class Missing
end

def read(k)
  k.instance_method("@fresh_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

k = ARGV.empty? ? Missing : Holder
# Reusing this local for a Data instance also exercises boxed dispatch.
o = Holder.new.freeze
begin
  o.instance_variable_set("@fresh_xyz", Integer("oops"))
rescue ArgumentError
  read(k)
rescue FrozenError
  p :early
end
begin
  o.instance_variable_set("@fresh_xyz", 1)
rescue FrozenError
  read(k)
end

def data_read(k)
  k.instance_method("@data_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

Point = Data.define(:v)
o = Point.new(1)
begin
  o.instance_variable_set("@data_xyz", Integer("oops"))
rescue ArgumentError
  data_read(k)
rescue FrozenError
  p :early
end
begin
  o.instance_variable_set("@data_xyz", 1)
rescue FrozenError
  data_read(k)
end

# A concrete receiver evaluates the value before the frozen check too.
begin
  Holder.new.freeze.instance_variable_set("@typed_xyz", Integer("oops"))
rescue ArgumentError
  p :argument
end
begin
  Point.new(1).instance_variable_set("@direct_xyz", 1)
rescue FrozenError
  begin
    k.instance_method("@direct_xyz").bind_call(nil)
  rescue NameError => e
    p e.name
  end
end
