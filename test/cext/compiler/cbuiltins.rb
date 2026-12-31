require_relative "cbuiltins"
GC.start
p BuiltinClasses.classes
p BuiltinClasses.same(Time.at(0))
p BuiltinClasses.same("text")
