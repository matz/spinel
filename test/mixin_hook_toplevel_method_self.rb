# A mixin hook that calls a top-level method reading self runs that method
# with the module as self, as CRuby does, not the class that mixes it in.
def whoami(v)
  puts "whoami in #{self}"
  v
end

module Tagged
  def self.included(base)
    puts "included #{whoami(base.name)}"
    super
  end
end

module Marked
  def self.extended(base)
    puts "extended #{whoami(base.name)}"
  end
end

module Fronted
  def self.prepended(base)
    puts "prepended #{whoami(base.name)}"
    super
  end
  def hello = "front #{super}"
end

class Note
  include Tagged
  extend Marked
  def hello = "note"
  prepend Fronted
end

puts Note.new.hello
p Note.include?(Tagged)
