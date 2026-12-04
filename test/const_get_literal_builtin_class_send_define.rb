# A literal Object.const_get of a builtin class name calls the program's
# own const_get where a send of define_method writes it
Object.singleton_class.send(:define_method, :const_get) { |name, *rest| [:mine, name] }
p Object.const_get(:Time)
p Object.const_get(:StandardError)
