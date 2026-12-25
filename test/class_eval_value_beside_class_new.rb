# class_eval with a block on a value the facts bound to named classes runs
# the block on the class, also in a program where a Class.new makes a
# class elsewhere.
def id(v) = v
id("x") if ARGV.size > 99
class Q
  def self.tag = :q
end
id(Q).class_eval do
  p tag
  begin
    MISSING_NAME
  rescue NameError => e
    p [e.message, e.name]
  end
end
k = [Q, 1][0]
k.module_eval { p self }
v = [Q, 1][1]
begin
  v.class_eval { p :never }
rescue NoMethodError => e
  p e.name
end
Made = Class.new { def l = 1 }
p Made.new.l
