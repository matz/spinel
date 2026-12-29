# A reopened StandardError#to_s (kept in its class) and an Exception#to_s reopened under a
# condition that does not run leave an exception subclass's own message for puts.
class Object
  def to_s; "objs"; end
end
class StandardError
  def to_s; super; end
end
class Exception
end
if ARGV.size > 5
  class Exception
    def to_s; "EXC"; end
  end
end
class E < RuntimeError; end
puts E.new("m")
puts "#{E.new('q')}"
