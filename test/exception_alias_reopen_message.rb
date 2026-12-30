# Reopening a builtin exception class through a constant alias rewrites
# instance variables to the builtin ivar table, and reopening a builtin
# exception's #message or #to_s with a non-String return keeps other
# exceptions' stored message intact.
E = ArgumentError
class E
  def message = @message
  def set_msg(v) = (@message = v)
end

class KeyError
  def to_s = 42
end

class MyErr < StandardError; end

p(begin; raise "z"; rescue => e; e.message; end)
p(begin; [].fetch(0); rescue => e; e.message; end)
p(begin; raise MyErr, "hi"; rescue => e; e.message; end)
p(begin; raise MyErr, "hi"; rescue MyErr => e; e.message; end)
p(begin; raise ArgumentError, "arg"; rescue => e; e.message; end)

ae = ArgumentError.new("a")
ae.set_msg("custom")
p ae.message

p(begin; raise "z"; rescue => e; e.to_s; end)
p(begin; raise KeyError, "k"; rescue => e; e.to_s; end)
p(begin; raise KeyError, "k"; rescue => e; e.message; end)
