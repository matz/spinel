# respond_to? on a class held in a variable, where one class has its own respond_to? and respond_to_missing?.
class Hook
  def self.respond_to_missing?(n, a = false)
    puts "hook #{n} #{a}"
    n == :y
  end
end
class Both
  def self.respond_to?(n, a = false) = n == :own
  def self.respond_to_missing?(n, a = false)
    puts "not asked"
    true
  end
end
class Below < Both; end
class Super < Both; def self.respond_to?(n, a = false) = super; end
module Outer
  class Both; def self.respond_to_missing?(n, a = false) = n == :outer; end
end
class Plain; end
class HookUp; def self.respond_to_missing?(n, all) = n == :dyn; end
class OwnDown < HookUp; def self.respond_to?(n, a = false) = n == :own; end
class OwnUp; def self.respond_to?(n, a = false) = n == :own; end
class HookDown < OwnUp; def self.respond_to_missing?(n, all) = n == :dyn; end
class OneBoth
  def self.respond_to?(n, a = false) = n == :own
  def self.respond_to_missing?(n, all) = n == :dyn
end

def one(k) = k.respond_to?(:y)
def two(k, n) = k.respond_to?(n, true)
def held(k) = k.respond_to?(:own)
p held(Hook), held(Both)
[Hook, Both, Below, Super, Outer::Both, Plain].each { |k| p one(k), two(k, :own), two(k, :outer) }
p [Both, 1][ARGV.size].respond_to?(:y), [Hook, 1][ARGV.size].respond_to?(:y)

# read from an Array, beside a class with neither: the hook inherited, the respond_to? inherited, and both on one class
p [HookUp, OwnDown, Plain].map { |k| k.respond_to?(:dyn) }
p [OwnUp, HookDown].map { |k| k.respond_to?(:dyn) }
p [OneBoth, Plain].map { |k| k.respond_to?(:dyn) }
p [OneBoth, OwnDown, HookDown].map { |k| k.respond_to?(:own) }
