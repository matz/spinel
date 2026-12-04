# include?, member? and key? with a String argument that the program changes
# in place, on a boxed receiver that is a String Array or a String-keyed
# Hash: through a send with a run-time name and through a direct call.
class P
  def one(a) = a
end
def snd1(o, m, a) = o.__send__(m, a)
def inc(o, a) = o.include?(a)
def mem(o, a) = o.member?(a)
def key(o, a) = o.key?(a)
s = +"b"
s << ""
vals = [P.new, ["b"], ["x"], { "b" => 1 }, { "b" => "c" }, { "x" => [1] }]
vals.drop(1).each do |o|
  p snd1(o, "include?".to_sym, "b")
  p snd1(o, "member?".to_sym, s)
  p inc(o, s)
  p mem(o, s)
end
vals.drop(3).each do |o|
  p snd1(o, "key?".to_sym, "b")
  p key(o, s)
end
