# A Regexp local that a condition may leave nil is nil until a write has run:
# it is not the literal it is written from.
def run(flag)
  re = /a/ if flag
  p re
  p ["ab", "c"].any?(re), ["ab", "c"].all?(re), ["ab", "c"].none?(re), ["ab", "c"].one?(re)
  p(["ab", "c"].any? { |s| re === s })
  p ["ab", "c"].grep(re)
  p(re =~ "ab")
  case "ab"
  when re then p :matched
  else p :not_matched
  end
end
run(false)
run(true)

def made(flag)
  re = Regexp.new("b") if flag
  p(["ab", "c"].map { |s| re === s })
  p ["ab", nil].grep(re)
  case nil
  when re then p :nil_matched
  end
end
made(false)
made(true)

# a write the read always follows is the literal
def plain
  re = /c/
  p ["ab", "c"].grep(re), re
end
plain

