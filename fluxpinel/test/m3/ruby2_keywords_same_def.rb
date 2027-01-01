# The ruby2_keywords flag is that of the def or of the block, so each method
# that the same def or block makes has it, as an alias does
def flag(l) = Hash.ruby2_keywords_hash?(l.last)

ks = 3.times.map do |i|
  Class.new do
    def rest(*a) = a
    def other(*a) = a
    define_method(:block) { |*a| a }
    define_method(:plain) { |*a| a }
    alias_method :again, :rest
    ruby2_keywords(:rest, :block) if i == 1
  end
end
ks.each do |k|
  o = k.new
  p [flag(o.rest(a: 1)), flag(o.again(a: 1)), flag(o.other(a: 1)), flag(o.block(a: 1)), flag(o.plain(a: 1))]
end

b = proc { |*a| a }
p flag(b.call(a: 1))
k = Class.new { define_method(:made, &b); ruby2_keywords(:made) }
p flag(b.call(a: 1)), flag(k.new.made(a: 1)), flag(k.new.made({ a: 1 }))

def target(*a, k: 0) = [a, k]
m = Module.new do
  def self.pass(*a) = target(*a)
  def self.target(*a, k: 0) = [a, k]
  singleton_class.send(:ruby2_keywords, :pass)
end
p m.pass(1, k: 2), m.pass(1, 2)
