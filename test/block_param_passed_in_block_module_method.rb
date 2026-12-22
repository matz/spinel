# A method whose `&key` is passed on with `&` inside a block of its body, in a program where that block runs as a
# proc of its own (json makes the receiver boxed): the call cannot splice the method and runs its proc form.
require "json"

class Query
  attr_reader :terms

  def initialize(terms)
    @terms = terms
  end
end

module App
  def self.group(names, query, &key)
    query.terms.map { |_t| names.to_set(&key) }.first.to_a
  end
end

p App.group(["a/x", "b/y"], Query.new(["x"])) { |n| n[0] }

# a second call, with another block
p App.group(["xa", "yb", "xc"], Query.new(["q", "r"])) { |n| n[-1] }
