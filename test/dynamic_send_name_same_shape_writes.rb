class Plugin
  def plugin_a_init = "a ready"
  def plugin_b_init = "b ready"
  def other_one = "other"
  def other_two(x) = "two #{x}"
  def danger = raise("should not be named")
end
def boot(obj, early, name)
  if early
    m = "plugin_#{name}_init"
  else
    m = "plugin_#{name.upcase.downcase}_init"
  end
  obj.send(m)
end
p boot(Plugin.new, true, "a")
p boot(Plugin.new, false, "b")
begin
  boot(Plugin.new, true, "zz")
rescue NoMethodError => e
  p e.message
end
