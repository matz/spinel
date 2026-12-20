class Holder
end
class Missing
  k = ARGV.empty? ? Missing : Holder
  begin
    p(k.instance_method("fresh_field_xyz").bind_call(nil), attr_writer("fresh_field_xyz"))
  rescue NameError => e
    p e.name
  end
end
class Later
  k = ARGV.empty? ? Missing : Holder
  begin
    attr_writer("after_field_xyz"); p(k.instance_method("after_field_xyz").bind_call(nil))
  rescue NameError => e
    p e.name
  end
end
