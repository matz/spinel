# A #to_path, #to_ary or #to_proc defined at the top level is every object's:
# an implicit conversion of a program object calls it, as CRuby's does.
def to_path = "/x/top_path"
def to_ary = [1, 2]
def to_proc = proc { |x| x * 2 }
class Bar; end
class Own
  def to_ary = [9]
end

b = Bar.new
p File.basename(b), File.basename(self)
z = [Bar.new, 1].first
p File.basename(z)

p [3] + b, [3] + Own.new
x = [Bar.new, 1].first
p [3] + x
p [1, 2].map(&b)
