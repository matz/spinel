# `class Object; prepend N; end` after a call of something else: N's methods that carry a builtin's public name, with
# answers of another type than the builtin's, and a name no builtin has, called ahead of the prepend and after it
module N
  def to_s = 7
  def dup = :dup
  def clone(*a) = :clone
  def hash = "hash"
  def class = :class
  def respond_to?(*a) = :respond
  def is_a?(*a) = :is_a
  def zed(*a) = :zed
  def puts(*a) = :puts
  def rand(*a) = "rand"
end
class A; end

def early = (zed(1) rescue $!.class)
$stdout.write((zed(1) rescue $!.class).inspect, " ", early.inspect, "\n")

class Object; prepend N; end

def names(x) = [x.to_s, x.dup, x.clone, x.hash, x.class, x.respond_to?(:zork), x.is_a?(A)]
$stdout.write(names(A.new).inspect, "\n")
$stdout.write([zed(1), early, puts(3), rand(1), A.new.puts(1)].inspect, "\n")
