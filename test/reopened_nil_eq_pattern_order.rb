# nil as a pattern asks the == the program gives NilClass only once the definition has run, with any value, and not
# where &. ends the call.
def ask(x) = [[x, 1].any?(nil), nil === x, (case x when nil, 8..9 then 1 else 2 end), (case x; in nil then 1; else 2; end), [x, 1].grep(nil)]
def told(x) = p(ask(x), true === x)

told(:none)
class NilClass
  def ==(other)
    $asked += 1
    other.to_s == "none"
  end
end
$asked = 0
told(:none)
TrueClass.class_eval { def ==(other) = other == :yes }
told(:yes)

$asked = 0
def safe(pattern, x) = pattern&.===(x)
p safe(nil, "none"), safe(3, 3), $asked
def local(x)
  q = nil
  q&.===(x)
end
p local("none"), $asked

# a direct call with a String leaves the patterns their own values
p nil == "none", ask(:none), ask(4)

class NilClass
  def ==(other) = false
end
told(:none)
