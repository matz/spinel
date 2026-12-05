md = /(?<head>é)(?<optional>z)?(?<tail>b)/.match("éb")
m = [md, "other"][0]
def show_offset(value) = p(value)

start = m.begin(:optional)
finish = m.end("optional")
byte_start = m.bytebegin(2)
byte_finish = m.byteend(2)
p [start, finish, byte_start, byte_finish]
show_offset(m.begin(2))
show_offset(m.end(2))
show_offset(m.bytebegin(2))
show_offset(m.byteend(2))
p [m.begin(3), m.end(3), m.bytebegin(3), m.byteend(3)]
p((1..2).begin)

class Span
  def begin(n) = n + 2
end
s = [Span.new, "other"][0]
n = s.begin(3)
p n + 1
