class Application; end
module Options; end
class Namespace < Module; end

values = [String, Kernel, Application, Options, Namespace.new, Class.new, Module.new, Math, Class, Module]
2.times do
  values.each { |value| p [value.class, value.instance_of?(Class), value.instance_of?(Module)] }
end
