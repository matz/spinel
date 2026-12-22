# The conversion interns a method ID even without calling the Proc.
class First
end
class Second
end

def read(k)
  k.instance_method("late_render_xyz").bind_call(nil)
rescue NameError => e
  p e.name
end

def install(enabled)
  [].map(&"late_render_xyz".to_sym.to_proc) if enabled
end

k = ARGV.empty? ? First : Second
"late_render_xyz".to_sym
read(k)
install(false)
read(k)
install(true)
read(k)
