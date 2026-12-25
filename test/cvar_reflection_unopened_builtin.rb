# class_variable_defined? and class_variable_get on a builtin class or
# module the program does not reopen: no class variable is there, so
# defined? is false and get is CRuby's NameError (a name that is no class
# variable name is its own NameError); a reopened one keeps its variables
class Array
  @@made = 3
end
p String.class_variables
p Comparable.class_variable_defined?(:@@x)
p String.class_variable_defined?("@@y")
p Integer.class_variable_defined?(:@@z)
begin
  String.class_variable_get(:@@x)
rescue NameError => e
  p [e.class, e.message, e.name]
end
begin
  String.class_variable_defined?(:x)
rescue NameError => e
  p [e.class, e.message]
end
p Array.class_variable_defined?(:@@made), Array.class_variable_get(:@@made)
