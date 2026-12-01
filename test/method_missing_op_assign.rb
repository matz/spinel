# `recv.attr op= v`, `||=` and `&&=` on a receiver whose class handles attr
# and attr= in method_missing call method_missing for the reader, then for the
# writer, for a typed receiver and a boxed one.
class P
  def method_missing(n, *a) = (puts "P #{n} #{a.inspect}"; n.end_with?("=") ? a.first : (n == :request ? nil : 5))
  def respond_to_missing?(*) = true
end
class W; attr_accessor :request, :count; end
class B < P; def count=(v); puts "B count= #{v}"; end; end

q = P.new
q.request ||= 14
q.count += 2
q.request &&= 3
q.count &&= 4
p((q.count -= 1))
p((q.request ||= 9))

[P.new, W.new].each do |o|
  o.count = 1 if o.is_a?(W)
  o.request ||= 13
  o.count += 2
  p [o.request, o.count] if o.is_a?(W)
end
[P.new, B.new].each { |o| o.count += 1 }

class P; def bump = (self.count += 3); end
P.new.bump
def mk = (puts "mk"; P.new)
mk.count += 1

# under defined? nothing runs: "assignment"
p defined?(q.count += 1)
p defined?(q.request ||= 1)
# a literal self calls a private writer
class V
  def method_missing(n, *a) = (puts "V #{n}"; 5)
  def bump = (self.count += 1)
  private
  def count=(v); puts "V count= #{v}"; end
end
V.new.bump
class U
  def method_missing(n, *a) = (puts "U #{n}"; nil)
  def fill = (self.slot ||= 3)
  private
  def slot=(v); puts "U slot= #{v}"; end
end
U.new.fill
