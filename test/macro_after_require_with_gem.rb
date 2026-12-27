# A program that calls Kernel#gem activates the gem of each feature it
# requires. The activation defines nothing: a class-body macro called after
# a require in the body is run as it is in a program with no `gem`.
begin
  gem "margs_no_such_gem"
rescue LoadError => e
  puts e.class
end

class MargsRow
  def self.field(name)
    define_method(name) { name.to_s }
  end
  field :first
  require "set"
  field :last
end

r = MargsRow.new
p r.first, r.last
