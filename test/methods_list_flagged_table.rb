# A list of methods with many names that only the run tells is read from a table: each name is there once its def has
# run, asked again at each call, in the order and with the names around it that the program gives.
class Tool
  def always = 0
  if ARGV.empty?
    def a1 = 1
    def a2 = 2
    def a3 = 3
    def a4 = 4
    def a5 = 5
  end
  def between = 0
  if ARGV.any?
    def b1 = 1
    def b2 = 2
    def b3 = 3
  end
  unless ARGV.any?
    def c1 = 1
    def c2 = 2
    def c3 = 3
    def c4 = 4
  end
  def last = 0
end

class Sub < Tool
  def own = 1
  def always = 2
end

def listed(o) = (o.methods - Object.instance_methods).sort

t = Tool.new
s = Sub.new
p (t.public_methods(false) - Object.instance_methods).sort
p (t.methods - Object.instance_methods).sort
p (s.methods - Object.instance_methods).sort
p Tool.instance_methods(false).sort
p t.methods.include?(:late1), t.methods.include?(:b1), t.methods.include?(:a1)
p listed(t), listed(s)
class Tool
  if ARGV.empty?
    def late1 = 1
    def late2 = 2
    def late3 = 3
    def late4 = 4
  end
end
p listed(t), listed(s)
p (t.methods - Object.instance_methods).sort
p (s.methods - Object.instance_methods).sort
p Tool.instance_methods(false).sort
def pick(o) = (o.methods - Object.instance_methods).size
p pick(t), pick(s), t.methods.size == t.methods.uniq.size
