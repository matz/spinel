# A literal Object.const_get of a builtin class or module name calls the
# program's own const_get where define_singleton_method writes it
Object.define_singleton_method(:const_get) { |name, *rest| [:mine, name] }
p Object.const_get(:Time)
p Object.const_get(:StandardError)
p Object.const_get(:Signal)
