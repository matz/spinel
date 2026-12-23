module Around
  def each_char(&b) = (b ? super : :noblock)
  def each_line(*a, &b) = super
end
class String
  prepend Around
end
r = []
"xy".each_char { |c| r << c }
p r
l = []
"a\nb\n".each_line { |s| l << s }
p l
