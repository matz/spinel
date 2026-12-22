# The missing method is known when the class body is recorded. The
# spelling of its writer gets a method ID only if the declaration runs.
class Provider
  attr_writer :skipped_port_xyz unless ARGV.empty?
  attr_writer :standalone_port_xyz unless ARGV.empty?
  attr_writer :installed_port_xyz if ARGV.empty?
end

class Missing
  begin
    remove_method "skipped_port_xyz="
  rescue NameError => err
    p err.name
  end
  begin
    remove_method "installed_port_xyz="
  rescue NameError => err
    p err.name
  end
end

# A builtin ancestor leaves the removal check to the class body plan.
begin
  class Items < Array
    remove_method "standalone_port_xyz="
  end
rescue NameError => err
  p err.name
end
