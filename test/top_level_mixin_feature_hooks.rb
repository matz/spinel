# A top-level include or extend runs the module's own append_features or extend_object, which mixes nothing in unless it
# calls super.
def answers(name)
  send(name)
rescue NoMethodError
  puts "no #{name}"
end
module Quiet
  def self.append_features(base) = puts("quiet #{base}")
  def quiet = puts("quiet method")
end
include Quiet
answers :quiet
p Object.include?(Quiet)

module Loud
  def self.append_features(base)
    puts "loud #{base}"
    super
    puts "mixed in"
  end
  def self.included(base) = puts("included in #{base}")
  def loud = puts("loud method")
end
include Loud
loud
p Object.include?(Loud)

module Ext
  def self.extend_object(base)
    puts "extend #{base} #{base.class}"
    [1].each { |i| puts "#{i} #{base}" }
    super
  end
  def self.extended(base) = puts("extended #{base}")
  def ext = puts("ext method")
end
extend Ext
ext

module Never
  def self.extend_object(base) = puts("never")
  def self.extended(base) = puts("extended all the same")
  def never = puts("never method")
  def own = puts("module's")
end
def own = puts("own")
extend Never
answers :never
own

module First
  def first_one = puts("first")
end
module Second
  def self.extend_object(base) = puts("second #{base}")
  def first_one = puts("second")
end
extend First
extend Second
first_one

module A
  def self.append_features(base) = puts("A #{base}")
end
module B
  def self.append_features(base)
    puts "B #{base}"
    super
  end
  def bb = puts("bb")
end
include A, B
bb

module Both
  def self.append_features(base)
    base.class_eval { def two = 2 }
    super
  end
end
class K
  include Both
end
include Both
p K.new.two, two
