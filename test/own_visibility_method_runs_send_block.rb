# A class's own private or public runs the block of send(word, name) { }, on the class, its parent or a subclass. An unrelated class keeps the visibility edit.
class K
  def self.private(n) = yield(n)
  def foo = 1
  def self.go(i)
    v = i == 0 ? :private : :public
    send(v, :foo) { |n| [:ran, n] }
  end
end
p K.go(0)
p K.new.foo
class P2
  def self.public(n) = yield(n)
end
class K2 < P2
  def foo = 1
  def self.go(i)
    v = i == 0 ? :private : :public
    send(v, :foo) { |n| [:ran, n] }
  end
end
p K2.go(1)
p K2.new.foo
class K3
  def foo = 1
  def self.go(i)
    v = i == 0 ? :private : :public
    send(v, :foo) { |n| [:ran, n] }
  end
end
class S3 < K3
  def self.private(n) = yield(n)
end
p S3.go(0)
p K3.new.foo
class L4
  def foo = 2
  def self.go(n)
    v = n == 0 ? :private : :public
    send(v, :foo) { |a, b| [a, b] }
  end
end
L4.go(0)
begin
  L4.new.foo
rescue NoMethodError => e
  puts e.message
end
class K5
  def self.private; super; end
  def foo = 1
  def self.go(i)
    v = i == 0 ? :private : :public
    send(v, :foo) { |n| [:ran, n] }
  end
end
begin
  K5.go(0)
rescue ArgumentError => e
  puts e.message
end
p K5.new.foo
module Visibility
  def private(n) = yield(n)
end
class K6
  extend Visibility
  def self.private(n) = super
  def foo = 1
  def self.go(i)
    word = i == 0 ? :private : :public
    send(word, :foo) { |n| [:ran, n] }
  end
end
p K6.go(0)
p K6.new.foo
# A method that only calls super, or one the word never names, leaves the edit.
class K7
  def self.private(n) = super
  def foo = 7
  def self.go(i)
    word = i == 0 ? :private : :protected
    send(word, :foo) { |n| [:ran, n] }
  end
end
K7.go(0)
begin
  K7.new.foo
rescue NoMethodError => e
  puts e.message
end
class K8
  def self.public(n) = yield(n)
  def foo = 8
  def self.go(i)
    word = i == 0 ? :private : :protected
    send(word, :foo) { |n| [:ran, n] }
  end
end
K8.go(0)
begin
  K8.new.foo
rescue NoMethodError => e
  puts e.message
end
