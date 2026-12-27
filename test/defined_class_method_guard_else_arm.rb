# A class method no class answers raises CRuby's NoMethodError also where a
# definer runs in a method body, when every name it gives is written and none
# is the one called: Builder.make can make no Rails.root.
module Rails
  module HTML; end
end

class Builder
  def self.make = define_method(:hi) { :hi }
  def self.fields = attr_accessor(:one, "two")
end
Builder.make
Builder.fields

def root_or_nil = defined?(Rails.root) ? nil : Rails.root
p Builder.new.hi
p((root_or_nil rescue :raised))
begin
  Rails.env
rescue NoMethodError => e
  puts e.message
end

# a definer in a method body that does name it makes it
module Made; end
def make_it = Made.define_singleton_method(:made) { :made }
make_it
p Made.made
