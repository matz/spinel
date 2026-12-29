# respond_to? of a boxed value for names a later `class Object; prepend N; end` brings: Kernel's private functions
# (rand, which Random also has as a public method; format) and a name no builtin has, before the prepend and after it
module N
  def rand(*a) = :rand
  def format(*a) = :format
  def zed(*a) = :zed
end
class B; end

def asks(x)
  [x.respond_to?(:rand), x.respond_to?(:rand, true), x.respond_to?(:format), x.respond_to?(:format, true),
   x.respond_to?(:zed), x.respond_to?(:zed, true)]
end
def all = [1, "s", nil, true, :y, 1.5, [1], {a: 1}, B.new, B].each { |x| $stdout.write(asks(x).inspect, "\n") }

all
class Object; prepend N; end
$stdout.write("prepended\n")
all
