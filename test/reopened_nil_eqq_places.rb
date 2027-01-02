# The === a program gives NilClass, TrueClass or FalseClass is asked where its def
# stands beside a visibility word or in a begin, and beside an undef or a removal
# of another class's ===. The nil a number's variable holds asks NilClass#== as a
# literal nil does.
class Other
  def ===(o) = false
  undef ===
end
class Another
  def ===(o) = false
  remove_method :===
end
def asked = [[3].any?(nil), [3].any?(true), [3].any?(false)]

p asked
class NilClass
  public def ===(o) = o == 3
end
p asked
class TrueClass
  begin
    def ===(o) = o == 3
  rescue StandardError
    p 0
  end
end
p asked
class FalseClass
  def ===(o) = o == 3
rescue StandardError
  p 0
end
p asked, [1].any?(nil), [1].any?(true), [1].any?(false)
