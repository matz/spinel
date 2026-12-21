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

# A body declared later in the argument list cannot satisfy the lookup.
class Early
  k = ARGV.empty? ? Early : Holder
  begin
    p(k.instance_method("fresh_body_xyz").bind_call(nil), define_method("fresh_body_xyz") { :ok })
  rescue NameError => e
    p e.name
  end
end
