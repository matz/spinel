# A Class.new evaluated more than once whose block defines a method under a
# condition with an `else` arm that only has a value (`else 2`, `else [1]`)
# makes a class of its own at each evaluation, as one without the arm does.
def mk = Class.new { if ARGV.empty? then def self.x = 1 else 2 end }
p mk == mk
a = mk
b = mk
p a.singleton_class == b.singleton_class
p a.x, b.x

def mk2 = Class.new do
  if ARGV.size > 5
    :unused
  else
    def y = :y
    [1, :two, nil]
  end
end
c = mk2
d = mk2
p c == d, c.new.y, d.new.y
