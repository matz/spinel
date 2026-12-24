# A builtin's constructor the program defines (`def String.new`) runs the
# program's code, so a constant assigned after such a call may be read
# before it is there, also beside a builtin reopened for a new name only.
class Integer
  def cebc_extra = 1
end

def String.new(value)
  defined?(CEBC_LATE) ? CEBC_LATE : -1
end

CEBC_RESULT = String.new("x")
CEBC_LATE = 5
p CEBC_RESULT, CEBC_LATE, 1.cebc_extra
