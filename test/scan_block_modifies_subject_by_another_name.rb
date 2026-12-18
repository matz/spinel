# A scan block that changes the String under the scan through another name
# of it (a local assigned the subject, or the caller's argument) raises
# CRuby's "string modified".
def run(s, re, via)
  acc = []
  begin
    s.scan(re) { |m| acc << m; via << "z" if acc.size == 1 }
  rescue RuntimeError => e
    acc << e.message
  end
  acc
end

u = +"aab"
t = u
acc = []
begin
  u.scan("a") { |m| acc << m; t << "z" if acc.size == 1 }
rescue RuntimeError => e
  p e.message
end
p acc

re = /./
re = "x" if ARGV.size > 99
v = +"ab"
w = v
acc = []
begin
  v.scan(re) { |m| acc << m; w << "z" if acc.size == 1 }
rescue RuntimeError => e
  p e.message
end
p acc

x = +"abc"
n = x.size
acc = []
x.scan(/./) { |m| acc << m + n.to_s }
p acc
y = +"ab"
p run(y, re, y)
z = +"ab"
p run(z, /./, z)
q = +"ab"
p run(q, "a", q)
