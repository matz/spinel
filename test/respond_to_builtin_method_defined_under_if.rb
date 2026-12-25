# respond_to? of names that may be a method a builtin class defines only when a run-time condition holds
if !ARGV.any?
  class Array
    def extract_all = 5
  end
end
if ARGV.any? then class String
  def shout_all = 6
end end
class Zed
  def zed = 1
end
$n = 0
def name(s) = ($n += 1; s)
def ask(x, n) = x.respond_to?(name(n))
[[1], "s", Zed.new, nil, 3].each do |x|
  p [ask(x, :extract_all), ask(x, "shout_all"), ask(x, :zed), ask(x, "size")]
end
p $n
p [1].respond_to?(:extract_all), "s".respond_to?(:shout_all), "s".respond_to?(:shout_all, true)
z = ARGV.empty? ? nil : [1]
p z&.respond_to?(:extract_all)
begin
  p [1].respond_to?(ARGV.size)
rescue TypeError => e
  puts e.message
end

class Object
  def try(*args, &block)
    public_send(*args, &block) if respond_to?(args.first)
  end
end
p Zed.new.try(:frozen?), Zed.new.try(:nope), [1].try(:extract_all), "s".try(:shout_all), [1].try(:size)
