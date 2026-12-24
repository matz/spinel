# A wrapper aliased over a builtin class method it captured by another alias
# calls the builtin through the first name

p Time.at(0).utc.year
p Integer.sqrt(16)

class Time
  class << self
    def at_with(time, *args, **kwargs)
      return at_without(time, *args, **kwargs) unless args.empty? && kwargs.empty?
      at_without(time + 86400)
    end
    alias_method :at_without, :at
    alias_method :at, :at_with

    def two = [at_without(0).utc.day, self.at_without(0).utc.day, at(0).utc.day]
  end
end

p Time.at(0).utc.day
p Time.at(1, 2).utc.usec
p Time.at(1, 2, :millisecond).utc.usec
p Time.at(0, in: "+09:00").hour
p Time.at(0, 5, in: "+09:00").usec
p Time.at_without(0).utc.day
p Time.at_without(0, in: "+09:00").hour
p Time.two
p Time.respond_to?(:at_without)
p Time.send(:at_without, 0).utc.day

class Integer
  class << self
    def sqrt_with(n) = sqrt_without(n) + 100
    alias sqrt_without sqrt
    alias sqrt sqrt_with
  end
end
p Integer.sqrt(16), Integer.sqrt_without(16)
k = Integer
p k.sqrt(25), k.sqrt_without(25)

class File
  class << self
    def read_with(path) = read_without(path).upcase
    alias_method :read_without, :read
    alias_method :read, :read_with
  end
end
path = File.join(Dir.pwd, "alias_builtin_cmethod_rebound.txt")
File.write(path, "hi")
p File.read(path), File.read_without(path)
File.delete(path)

# the count is checked ahead of the keys, which are named together
def splat_at(*a, **h) = Time.at(*a, **h)
def message
  yield
rescue ArgumentError => e
  e.message
end
p message { splat_at(1, 2, 3, 4, bogus: 1) }
p message { splat_at(0, a: 1, b: 2) }
p message { splat_at(0, a: 1, in: "+09:00") }

# a visibility call on the same name in another class leaves the wrapper alone
class Other
  def at_without = 1
  private :at_without
end
p Time.at_without(0).utc.day, Other.new.respond_to?(:at_without)
