# A builtin class's Method of a name it has no class method of raises the
# NameError CRuby raises where the capture runs, and the program goes on.
begin
  String.method(:minmax)
rescue NameError => e
  p e.class
  puts e.message
  p e.name
  # (the receiver is the class's singleton class)
  p e.receiver
  p e.receiver.equal?(String.singleton_class)
end
begin
  Integer.method(:no_such_thing)
rescue NameError => e
  puts e.message
end
# (a name longer than a fixed message buffer)
begin
  Float.method(:a_very_long_method_name_that_no_class_has_at_all_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa_end)
rescue NameError => e
  puts e.message
end
p String.new("ok")
