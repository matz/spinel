def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue Exception => e
  puts "#{l}: #{e.class} #{e.message} #{e.is_a?(NameError) ? e.name.inspect : ""}"
end
BAD = ["", "1a", "a b", "a-b", "@", "@1", "@@a", "a?", "a!", "a=", "A", "@a?", "é", "@é", "a\u00a0", "[]", "+", "$a", "@A", "_", "@_", "a.b", :"x y", :"@ok"]
o = Object.new
BAD.each do |n|
  t("ivar_defined #{n.inspect}") { o.instance_variable_defined?(n) }
  t("ivar_get #{n.inspect}") { o.instance_variable_get(n) }
  t("ivar_set #{n.inspect}") { Object.new.instance_variable_set(n, 1) }
  t("ivar_remove #{n.inspect}") { Object.new.remove_instance_variable(n) }
  %i[attr attr_reader attr_writer attr_accessor].each { |m| t("#{m} #{n.inspect}") { Class.new.send(m, n) } }
end
class Ts
  def initialize(s) = @s = s
  def to_str = (print("[to_str]"); @s)
end
t("attr to_str") { Class.new.attr_accessor(Ts.new("ab")) }
t("attr_writer to_str") { Class.new.attr_writer(Ts.new("ab")) }
t("attr two") { Class.new.attr_reader(:a, "b", Ts.new("c")) }
t("attr partial") { c = Class.new; (c.attr_reader(:good, "b d") rescue p($!.class)); c.instance_methods(false) }
t("ivar_defined to_str") { o.instance_variable_defined?(Ts.new("@x")) }
t("ivar_set to_str") { o.instance_variable_set(Ts.new("@x"), 1) }
t("ivar_defined to_str 2") { o.instance_variable_defined?(Ts.new("@x")) }
t("attr nil") { Class.new.attr_reader(nil) }
t("ivar_defined nil") { o.instance_variable_defined?(nil) }
