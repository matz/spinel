def trace
  yield
rescue => e
  p e.class, e.backtrace_locations.first.label
end

bad = "\xff".b
trace { s = +"é"; s << bad }
trace { s = +"é"; s.<<(bad) }
trace { s = +"é"; s.<<(*[bad]) }
trace { s = +"é"; s.<<(bad) {} }
trace { s = +"é"; s.concat(bad) }
trace { "x".freeze << "y" }
class Text < String; end
trace { Text.new("é") << bad }

s = +"x"
p (s << s).equal?(s), s
def s.<<(str) = [:singleton, str]
p s << "a"
class String
  def <<(str) = [:own, str]
end
p (+"x") << "b"
