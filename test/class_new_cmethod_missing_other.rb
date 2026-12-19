# A class method_missing of one class or module answers a class value of its
# own line only: a call on Class.new(Other) of a method no class defines
# raises NoMethodError, where a module's or an unrelated class's own
# method_missing is in the program (faraday's `class << self` on Faraday).
module Fwd
  class << self
    private

    def method_missing(name, *args)
      name == :hello ? [:fwd, args] : super
    end
  end
end

class Base
  def self.method_missing(name, *args) = [:base, name, args]
end

class Other; end

def on_base = Class.new(Base).socks_proxy("localhost", 1080, username: nil)
def on_other = Class.new(Other).socks_proxy("localhost", 1080, username: nil)

p Fwd.hello(1)
p on_base
begin
  on_other
rescue NoMethodError => e
  p e.class, e.name
end
begin
  Class.new(Other).socks_proxy
rescue NoMethodError => e
  p e.name
end
p Class.new(Base).other(2)
