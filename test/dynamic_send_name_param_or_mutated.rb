class Plugin
  def plugin_a_init = "a ready"
  def danger = "danger reached"
end
def boot(obj, m, name, early, late)
  if early
    m = "plugin_#{name}_init"
  elsif late
    m = "plugin_#{name.upcase.downcase}_init"
  end
  obj.send(m)
end
p boot(Plugin.new, "danger", "a", false, false)
p boot(Plugin.new, "x", "a", true, false)
def one(obj, m, name, early)
  m = "plugin_#{name}_init" if early
  obj.send(m)
end
p one(Plugin.new, "danger", "a", false)
def mut(obj, name)
  m = "plugin_#{name}_init"
  m.replace("danger") if name == "z"
  obj.send(m)
end
p mut(Plugin.new, "z")
