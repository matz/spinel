# An autoload's file loads where a statement after it can reach the name: a call
# or a def in a class body reaches it only through a method the class itself
# can have, and a method_missing or a method_added of another object does not
require_relative "autoload_class_body_self/kit"

# (Group's file needs all of Base, whose body only names like Kit's methods)
p Kit::Group.prepare, Kit::Group.new.after
p Kit::Task.prepare, Kit::Task.new.after

# the class can have the method: the file loads ahead of the body
require_relative "autoload_class_body_self/reached"
p PLACES, NOTE
p $log
