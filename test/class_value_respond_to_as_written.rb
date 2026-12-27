# A class's own respond_to? called on a class value gets the arguments as written, and what it gives stays as it is.
class Hook
  def self.respond_to_missing?(n, a = false)
    puts "hook #{n.inspect} #{a}"
    n == :y
  end
end
class Plain; end
class Text; def self.respond_to?(n, a = :none) = n == "own" ? [n, a] : nil; end
class Count
  def self.respond_to?(*args) = args.size == 1 ? 5 : args
  def self.respond_to_missing?(n, all) = n == :y
end
def as_given(k, n) = k.respond_to?(n)
def with_all(k, n) = k.respond_to?(n, true)
p as_given(Text, "own"), as_given(Text, :own), as_given(Hook, "y"), as_given(Count, "y"), as_given(Plain, "own")
p with_all(Text, "own"), with_all(Hook, "zz"), with_all(Count, "y")
p [Text, Hook, Count, Plain].map { |k| k.respond_to?("own") }
