# `&x` where x is a Symbol a builtin made at run time, beside a Proc or
# another value: the Symbol's own block, as CRuby converts it.
class A
  attr_reader :zed
  def self.lit(k) = send(k, false)
  def own_thing = "own"
  def other_thing = "other"
end
class Keep
  def initialize(n) = @n = n || :size
  def run(o) = [o].map(&@n)
end
def visit(l, &b) = l.map(&b)
def none(l, &b) = b ? l.map(&b) : :none
def show(t)
  puts "#{t}: #{yield.inspect}"
rescue NoMethodError, TypeError => e
  puts "#{t}: #{e.class} #{e.message}"
end
i = ARGV.size + 1
pr = ->(z) { z.class }
a = A.new
own = A.instance_methods(false).select { |n| n.to_s.end_with?("_thing") }.sort
show("item") { x = [:size, own[0], pr][i]; visit([a], &x) }
show("proc") { x = [:size, own[0], pr][i + 1]; visit([a], &x) }
show("literal") { x = [:size, own[0], pr][i - 1]; visit(["abc"], &x) }
show("nil") { x = [pr, own[7]][i]; none([a], &x) }
show("integer") { x = [pr, own.size][i]; visit([a], &x) }
show("map") { x = [pr, %w[OWN_THING].map { |s| s.downcase.to_sym }[0]][i]; visit([a], &x) }
show("map next") { x = [pr, %w[OWN_THING].map { |s| next s.downcase.to_sym if i > 0; 3 }[0]][i]; visit([a], &x) }
show("map sym") { x = [pr, "size x".split.map(&:to_sym)[0]][i]; visit(["abc"], &x) }
show("members") { x = [pr, Struct.new(:first).members[0]][i]; visit([[1]], &x) }
show("name") { x = [pr, A.instance_method(:own_thing).name][i]; visit([a], &x) }
show("min") { x = [pr, A.instance_methods(false).min][i]; visit([a], &x) }
show("max") { x = [pr, own.max(1)[0]][i]; visit([a], &x) }
show("each") { own.map { |n| visit([a], &n) } }
show("missing") { x = [pr, own[0]][i]; visit([3], &x) }
names = A.lit((ARGV[0] || "INSTANCE_METHODS").downcase.to_sym).sort
first, second = names
show("send item") { visit([a], &names[0]) }
show("send masgn") { visit([a], &second) }
show("send hash") { h = { s: :size, n: names[1], l: pr }; visit([a], &h[:n]) }
show("send table") { t = { "k" => :size }; names.each { |n| t[n.to_s] = n }; visit([a], &t["own_thing"]) }
show("send each") { names.map { |n| visit([a], &n) } }
show("send ivar") { [Keep.new(names[0]).run(a), Keep.new(nil).run("abc")] }
