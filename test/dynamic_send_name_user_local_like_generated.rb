class Plugin
  def plugin_a_init = "a ready"
  def danger = "danger reached"
end
def change_name(s) = s.replace("danger")
def boot(obj, name, early)
  if early
    __us_name = "plugin_#{name}_init"
  else
    __us_name = "plugin_#{name.upcase.downcase}_init"
  end
  change_name(__us_name) if name == "z"
  obj.send(__us_name)
end
p boot(Plugin.new, "a", true)
p boot(Plugin.new, "z", false)
