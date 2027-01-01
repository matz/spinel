require_relative "errclasses"
GC.start
p ErrorClasses.classes
begin
  ErrorClasses.fail_key
rescue IndexError => e
  p [e.class, e.message]
end
