# A Class compared with a literal where the program gives class objects a ==
# of their own: the answer is the program's, so the comparison is refused.
class K
  def self.==(other) = true
end
def f(x) = [x == 1, (case x when 1 then 1 else 2 end)]
p f(K), f(String)
