# A class value can see the same accessor before and after each write.
class Provider
end
class Child < Provider
end

def read(k)
  m = k.instance_method("late_xyz")
  p m.name, m.owner
rescue NoMethodError => e
  p e.name, e.args, e.receiver
rescue NameError => e
  p e.name, e.receiver
end

def writer(k)
  m = k.instance_method("late_xyz=")
  p m.owner, m.parameters
rescue NameError => e
  p e.name, e.receiver
end

read(ARGV.empty? ? nil : Provider)
read(Provider)
class Provider
  def self.method_added(name)
    p name
    writer(ARGV.empty? ? Child : Provider)
  end
  attr_accessor "late_xyz"
end
read(Provider)

k = ARGV.empty? ? Child : Provider
saved = k.instance_method("late_xyz")
class Provider
  attr_reader "late_xyz"
end
p saved.source_location, k.instance_method("late_xyz").source_location
# A namesake outside the receiver set must not need a binding arm.
class Other
  attr_accessor :late_xyz
end
p Other.new.late_xyz
obj = k.new
p k.instance_method("late_xyz=").bind_call(obj, 42)
p saved.bind_call(obj)
