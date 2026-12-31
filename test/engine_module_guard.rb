module Fast
  def self.supported? = RUBY_ENGINE == "jruby"
end
if Fast.supported?
  p 1.singleton_class.include?(Kernel)
else
  puts "plain"
end

module Fast
  def self.local? = RUBY_ENGINE != "jruby"
end
unless Fast.local?
  p 2.singleton_class.include?(Kernel)
end

module Counted
  @calls = 0
  def self.asked?
    @calls += 1
    RUBY_ENGINE == "jruby"
  end
  def self.calls = @calls
end
puts "called" if Counted.asked?
p Counted.calls

module Changed
  def self.old? = RUBY_ENGINE == "jruby"
end
module Changed
  def self.old? = true
end
puts "changed" if Changed.old?

module Replaced
  def self.available? = RUBY_ENGINE == "jruby"
end
Replaced.define_singleton_method(:available?) { true }
puts "replaced" if Replaced.available?

module Aliased
  def self.known? = RUBY_ENGINE == "jruby"
  class << self
    def current? = true
    alias known? current?
  end
end
puts "alias" if Aliased.known?
