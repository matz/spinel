# Regression test for root_kinds_at cache key in codegen_call_poly.c:
# Must not contain any `< BasicObject` blank-slate class (otherwise e->blank
# adds the blank slate to ahead[] and masks the nahead==1 collision).
# 1. Ordinary boxed call (ahead=["String"]) then rebound vcall (ahead=["BasicObject"]):
#    non-guard value (Integer) in instance_eval must still raise NameError.
# 2. Rebound vcall (ahead=["BasicObject"]) then ordinary boxed call (ahead=["String"]):
#    both String and Regexp must still dispatch properly and Integer raise NoMethodError.
class Regexp
  def strip
    :re_strip
  end
  def chomp
    :re_chomp
  end
end

["  hi  ", /a/, 1].each do |v|
  begin
    p [:strip_call, v.strip]
  rescue NoMethodError => e
    p [:strip_call, e.class, e.name]
  end
end
[/a/, "  hi  ", 1].each do |v|
  begin
    p [:strip_ie, v.instance_eval { strip }]
  rescue NameError => e
    p [:strip_ie, e.class, e.name]
  end
end

[/a/, "hi\n", 1].each do |v|
  begin
    p [:chomp_ie, v.instance_eval { chomp }]
  rescue NameError => e
    p [:chomp_ie, e.class, e.name]
  end
end
["hi\n", /a/, 1].each do |v|
  begin
    p [:chomp_call, v.chomp]
  rescue NoMethodError => e
    p [:chomp_call, e.class, e.name]
  end
end
