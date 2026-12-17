# A top-level `def check` is a private method of Object. StringScanner's own
# (native) check answers ahead of it, as in CRuby, including for
# a subclass. Object's private method still refuses an explicit receiver.
require "strscan"

def check(label, got, want) = puts("#{label}: #{got == want}")

s = StringScanner.new("abc123")
p s.check(/[a-z]+/)
p s.check("abc")
check "scanner untouched", s.pos, 0

class Plain; end
begin
  Plain.new.check("x", 1, 1)
rescue NoMethodError => e
  puts e.message
end

class Scanner < StringScanner; end
p Scanner.new("abc").check("ab")
