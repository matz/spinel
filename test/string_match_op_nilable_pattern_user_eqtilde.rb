# `str =~ pattern` with a pattern that may be nil: a program class's own =~
# does not make a String receiver's match untyped, and a nil pattern
# (a parameter defaulting to nil) answers nil
class Matcher
  def =~(other) = false
end

def find(line, pattern)
  line.strip =~ pattern
end
p find(" ab ", /b/)
p find(" ab ", nil)

def find2(line, pattern = nil)
  line.strip =~ pattern
end
p find2(" error at 3 ", /at/)
p find2(" error at 3 ")

def msg_matches(msg)
  begin
    raise ArgumentError, "wrong array length at 0"
  rescue => e
    !(e.message =~ msg).nil?
  end
end
p msg_matches(/length at/)
p msg_matches(nil)
p Matcher.new =~ 1
