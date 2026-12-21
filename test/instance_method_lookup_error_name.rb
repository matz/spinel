# A name in evaluated text gets its ID when that text is compiled.
class Provider
end
module Missing
end

def read(k)
  p k.instance_method("late_render_xyz").owner
rescue NameError => e
  p e.name, e.receiver, e.message
end

k = ARGV.empty? ? Missing : Provider
read(k)
class Provider
  class_eval("def late_render_xyz = :ok")
end
read(k)
read(Provider)
