# the hooks of a constant that is not there, and of objects that have no const_get
class Auto
  FOUND = 1
  def self.const_missing(name)
    "auto #{name.inspect}"
  end
end
class Below < Auto; end
class Maker
  def self.const_missing(name)
    raise NameError, "no #{name} here" if name == :Bad
    name.to_s * 2
  end
end
class Plain; end
def try(mod, name)
  mod.const_get(name)
rescue NameError => e
  "#{e.class} #{e.message}"
end
[Auto, Below, Maker, Plain, Object].each do |m|
  %w[FOUND Missing Bad String Auto lower].each { |n| p [m, n, try(m, n)] }
end

module Ghost
  def self.respond_to_missing?(name, all = false) = name == :spooky || super
  def self.method_missing(name, *args) = name == :spooky ? [name, args] : super
  BOO = 3
end
[Ghost, Plain].each do |m|
  p try(m, "BOO"), m.respond_to?(:const_get), m.respond_to?(:spooky)
end
p Ghost.spooky(1)

class Proxy
  def method_missing(name, *args) = "proxied #{name} #{args.inspect}"
  def respond_to_missing?(name, all = false) = true
end
[Proxy.new].each { |x| p x.const_get("X".dup), x.const_defined?("Y".dup) }
