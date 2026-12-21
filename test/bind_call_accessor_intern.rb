# A writer interns its base name only when the method body installs it.
class Host
  def self.install(enabled)
    attr_writer "first_field", "body_reader_xyz" if enabled
  end
end
class Missing
end

def query(k)
  k.instance_method("body_reader_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

k = ARGV.empty? ? Missing : Host
query(k)
Host.install(false)
query(k)
Host.install(true)
query(k)
