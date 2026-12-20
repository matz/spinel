# A builtin class's Method of a name it has no class method of raises the
# NameError CRuby raises where the capture runs, and the program goes on.
begin
  String.method(:minmax)
rescue NameError => e
  p e.class
  puts e.message
  p e.name
end
begin
  Integer.method(:no_such_thing)
rescue NameError => e
  puts e.message
end
p String.new("ok")
