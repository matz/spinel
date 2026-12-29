# `=~`, `!~` and `~` on a value that may be of several classes.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue NoMethodError => e
  puts "#{l}: #{e.message}"
end

class M
  def =~(o) = :m
  def ~ = :tilde
end
class Below < M
  def =~(o) = nil
  def ~ = "below"
end
class Plain; end

vals = [M.new, Below.new, Plain.new, "ax", :ax, nil, 5]
vals.each_with_index do |v, i|
  t("#{i} =~ re") { v =~ /x/ }
  t("#{i} !~ re") { v !~ /x/ }
  t("#{i} =~ var") { re = [/x/, nil][0]; v =~ re }
end
[M.new, Below.new, Plain.new, nil, 5].each_with_index do |v, i|
  t("#{i} =~ 1") { v =~ 1 }
  t("#{i} !~ 1") { v !~ 1 }
end
puts "matched" if vals[0] =~ /zz/
puts "not matched" if vals[1] !~ /x/
[M.new, Below.new, 5].each { |v| p ~v }
t("no ~") { ~[Plain.new, 1][0] }

class Gone
  def =~(o) = :own
  undef =~
end
t("undefined") { [Gone.new, 1][0] =~ 1 }
t("undefined, not") { [Gone.new, 1][0] !~ 1 }
