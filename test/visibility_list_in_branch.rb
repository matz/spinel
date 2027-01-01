# private, protected and public of a literal list in a branch of a class body
def try
  p yield
rescue NoMethodError => e
  puts e.message
end

class Splat
  def a = 1
  def b = 2
  if ARGV.empty?
    private(*%i[a b])
  end
end
try { Splat.new.a }
try { Splat.new.b }

class Each
  def a = 1
  def b = 2
  def c = 3
  unless ARGV.empty?
    public :a
  else
    [:b].each { |x| private x }
    %w[c].each { |x| protected x }
  end
end
try { Each.new.a }
try { Each.new.b }
try { Each.new.c }

class Arms
  def a = 1
  def b = 2
  def c = 3
  case ARGV.size
  when 0
    private :a, *[:b]
  else
    private(*[:c])
  end
end
p Arms.private_instance_methods(false).sort
try { Arms.new.c }

class Skipped
  def a = 1
  private(*[:a]) if ARGV.size > 3
  %i[a].each { |x| private x } if ARGV.size > 3
end
try { Skipped.new.a }

class TwoDefs
  if ARGV.empty?
    def b = 2
    private(*%i[b])
  else
    def b = 3
    %i[b].each { |n| private n }
  end
end
try { TwoDefs.new.b }
