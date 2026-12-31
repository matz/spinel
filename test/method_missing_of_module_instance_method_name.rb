# A class-side method_missing answers names that are instance methods of the
# module, or of another class, and a call that may run before its def raises
# NoMethodError until then.
def ask
  Shell.get_var(1)
rescue NoMethodError => e
  e.message
end

def ask_block
  Shell.each_var(1, 2) { |x| x + 1 }
rescue NoMethodError => e
  [e.message, e.name, e.args]
end

def ask_other
  Shell.only_other(1)
rescue NoMethodError => e
  e.message
end

def ask_class
  Tool.get_var(1)
rescue NoMethodError => e
  e.message
end

module Shell; end
class Tool; end
p ask, ask_block, ask_other, ask_class

module Shell
  class << self
    def method_missing(name, *args, &blk) = [name, args, blk && blk.call(1)]
    def respond_to_missing?(*) = true
  end

  def get_var(name) = [:var, name]
  def each_var(*names) = names.map { |n| yield n }
end

class Tool
  def self.method_missing(name, *args) = [:tool, name, args]
  def self.respond_to_missing?(*) = true
  attr_reader :get_var
end

class Other
  include Shell
  def only_other(x) = x
end

p ask, ask_block, ask_other, ask_class
p Other.new.get_var(3), Other.new.each_var(1, 2) { |x| x * 2 }, Other.new.only_other(4)
p Tool.new.get_var
