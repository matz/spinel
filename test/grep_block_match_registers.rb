# grep and grep_v given a block set the caller's $~, which the block reads
p ["aba", "aca"].grep(/a(.)a/) { $1 }
p ["aba", "aca"].grep(/a(.)a/) { |x| $~[1] + x }
p $1
p %w[ab cd].grep_v(/a(.)/) { |x| $1.inspect + x }
p [:aba, "aca", nil, 3].grep(/a(.)a/) { $1 }
def g(a, r) = a.grep(r) { $1 }
p g(["xay"], /x(.)y/), g(["q", "xby"], /x(.)y/)
r = /k(\d)/
p ["k1", "k2", "z"].grep(r) { |s| $1.to_i }
p ["k1", "k2", "z"].each_with_index.map { |s, i| s =~ r ? $1 : i }
p ["k1", "z"].any? { |s| s =~ r && $1 == "1" }
p({"k1" => 1}.keys.grep(r) { $~.pre_match + $1 })
p ("a1".."a3").grep(/a(\d)/) { $1 }
class E
  include Enumerable
  def each
    yield "k7"
    yield "k8"
  end
end
p E.new.grep(r) { $1 }
p ["k1", "k2"].grep(r)
p $~
"zz9" =~ /(9)/
p ["k1", "zz"].grep(r) { $1 }
p $1
# a block handed on leaves the caller's $~ alone
def relay(a, r, &b) = a.grep(r, &b)
"zz9" =~ /z(\d)/
p relay(["k3", "k4"], /k(\d)/) { |x| x.upcase }
p $1
def each_g(a) = a.grep(/k(\d)/) { |x| [x, $1] }
p each_g(["k3", "q"])
