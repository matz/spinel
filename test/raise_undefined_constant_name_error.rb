# A raise of a constant the program defines nowhere raises its NameError,
# before the message is used.
begin
  raise Ex, "boom"
rescue StandardError => e
  p [e.class, e.message]
end
class Foo
  def m = raise(Ex2, "b")
  def n = raise(Ex3)
end
[:m, :n].each do |s|
  Foo.new.send(s)
rescue NameError => e
  p e.message
end
begin
  raise ArgumentError, "known"
rescue => e
  p [e.class, e.message]
end
