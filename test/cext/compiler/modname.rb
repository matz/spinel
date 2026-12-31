require_relative "modname"
module Outer
  module Inner
    def self.name = "overridden"
    class Item; end
  end
end

def show_name(klass)
  s = ModuleNames.of(klass)
  p s, s.frozen?, s.equal?(ModuleNames.of(klass))
end
show_name(Outer::Inner)
show_name(Outer::Inner::Item)
show_name(Integer)
show_name(ModuleNames)
p ModuleNames.of(Outer.singleton_class)
p ModuleNames.of(Class.new)
p ModuleNames.of(Module.new)
