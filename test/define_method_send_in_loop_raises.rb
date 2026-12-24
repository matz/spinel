# A define_method or define_singleton_method with a name built at run time,
# sent or run in a block, was dropped with no error and
# its arguments were never evaluated. Each call now raises
# NotImplementedError after it evaluates them.
$seen = []
def note(x)
  $seen << x
  x
end

class K
  def self.own
    yield 1
    yield 2
  end

  def self.in_each = [1, 2].each { |i| send(:define_method, note("a#{i}")) { i } }
  def self.in_times = 2.times { |i| self.__send__(:define_method, note("b#{i}")) { i } }
  def self.in_index = [1, 2].each_with_index { |i, _| public_send(:define_method, note("c#{i}")) { i } }
  def self.in_own = own { |i| K.send(:define_method, note("d#{i}")) { i } }
  def self.constant = [1, 2].each { |i| K.define_method(note("e#{i}")) { i } }
  def self.singleton = [1, 2].each { |i| define_singleton_method(note("f#{i}")) { i } }
  def self.sent_singleton = [1, 2].each { |i| send(:define_singleton_method, note("g#{i}")) { i } }
  def self.literal = send(:define_method, note(:h1)) { 1 }
end

%i[in_each in_times in_index in_own constant singleton sent_singleton literal].each do |name|
  $seen.clear
  begin
    K.send(name)
  rescue NotImplementedError
  end
  p [name, $seen.empty?]
end

# a one-statement loop over a definer on another receiver builds as before
class K0
  def self.go
    [1].each { K0.define_method(:m1) { 1 } }
    3
  end
end
K0.go
p 1
class K1
  [1].each { K1.send(:define_method, :m1) { 1 } }
  [1].each { singleton_class.define_method(:m2) { 1 } }
  [1].each { singleton_class.send(:define_method, :m3) { 1 } }
  def self.go
    [1].each { singleton_class.define_method(:m4) { 1 } }
    [1].each { singleton_class.send(:define_method, :m5) { 1 } }
    4
  end
  def go
    [1].each { singleton_class.define_method(:m6) { 1 } }
    [1].each { singleton_class.send(:define_method, :m7) { 1 } }
    5
  end
end
p K1.go, K1.new.go
[1].each { singleton_class.define_method(:t1) { 1 } }
[1].each { singleton_class.send(:define_method, :t2) { 1 } }
[:m1].each { |n| singleton_class.define_method(n) { 1 } } if ARGV.size > 0
[:m1].each { |n| singleton_class.send(:define_method, n) { 1 } } if ARGV.size > 0
p 2
