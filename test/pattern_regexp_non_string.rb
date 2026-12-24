# A Regexp pattern matches a String, a Symbol and an object with to_str;
# an Array, a Hash, a Range or an object without to_str is no match.
class Arr
  def deconstruct = [1]
end
class Ts
  def to_str = "abc"
end
def t(lab) = (puts "#{lab} #{yield.inspect}" rescue puts "#{lab} #{$!.class}: #{$!.message}")
t("hash") do
  case {a: 1}
  in /a/ then :ok
  else :no
  end
end
t("hash in") { ({"a" => 1} in /a/) }
t("array") do
  case [1, "a"]
  in /a/ then :ok
  else :no
  end
end
t("array =>") { [1, "a"] => /a/; :ok }
t("range") { ((1..3) in /1/) }
t("object") do
  case Arr.new
  in /a/ then :ok
  else :no
  end
end
t("object in") { (Arr.new in /a/) }
t("to_str") { (Ts.new in /b/) }
t("sym") { (:a in /a/) }
t("boxed") { ([[1, "a"], 0][0] in /a/) }
