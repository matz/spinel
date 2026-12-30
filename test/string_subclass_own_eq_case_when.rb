# A String subclass with its own == takes String#=== in case/when:
# String#=== compares the bytes and never calls the subclass's ==.
class SS < String
  def ==(o) = true
end
class S2 < SS; end
class S3 < String
  def ===(o) = (o == 5)
end
class T2 < String; end

t = SS.new("q")
u = S2.new("q")
w = S3.new("q")
v = T2.new("q")

["", "q", 1, nil, [1]].each { |x| print(case x when t then 1 else 0 end) }
puts
p(case "zz" when t then 1 else 0 end)
p(case 1 when t then 1 else 0 end)
p(case "q" when t then 1 else 0 end)
p(case SS.new("q") when t then 1 else 0 end)
p(case u when t then 1 else 0 end)
p(case "q" when u then 1 else 0 end)
p(case 5 when w then 1 else 0 end)
p(case "q" when w then 1 else 0 end)
p(case :q when t then 1 else 0 end)
p(case nil when t then 1 else 0 end)
p(case "z" when "a", t then 1 else 0 end)
p(case "q" when "a", t then 1 else 0 end)
p(case "q" when *[t] then 1 else 0 end)
p(case "q" when v then 1 else 0 end)
p(case "r" when v then 1 else 0 end)
p(["q", "r", 2, nil, :q].map { |x| case x when u then 1 else 0 end })

def pick(s, x) = (case x when s then 1 else 0 end)
p [pick(t, "q"), pick(t, "r"), pick("q", "q"), pick("q", t), pick(t, 3)]
p(%w[q r q].grep(t))
p(["q", 1].any?(t), [1, 2].any?(t), ["r"].none?(t))
