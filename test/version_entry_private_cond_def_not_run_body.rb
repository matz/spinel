# A private top-level conditional def that did not run, called on an
# explicit receiver from a method body: the undefined method's
# NoMethodError, not the private method's.

if ARGV.size > 0
  def pw = :w
elsif ARGV.size > 1
  def pw = :v
end
def via(o) = (o.pw rescue [$!.class, $!.message])
p via(Object.new)
p via(1)
p [Object.new, 2].map { |x| via(x) }
