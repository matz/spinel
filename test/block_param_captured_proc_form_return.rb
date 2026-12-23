require "json"

class Query
  attr_reader :terms

  def initialize(terms)
    @terms = terms
  end
end

module App
  module_function

  def build(names)
    table = {}
    names.each { |n| table[n] = [n] }
    table
  end

  def group(table, query, &key)
    sets = query.terms.map { |_t| table.keys.to_set(&key) }
    table.keys.select { |n| sets.first.include?(key.call(n)) }
  end

  def counts(table, &key)
    seen = table.keys.map { |n| key.call(n) }
    seen.size
  end

  def run
    names = group(build(["a/x", "b/y"]), Query.new(["x"])) { |n| n[0] }
    p names
    p names.map(&:upcase)
    p counts(build(["p", "q", "r"])) { |n| n * 2 }
    names
  end
end

def top_group(h, &blk)
  out = h.keys.map { |k| blk.call(k) }
  h.keys.reject { |k| out.include?(k) }
end

p App.run
r = top_group({ "a" => 1, "b" => 2 }) { |k| k == "a" ? "a" : "z" }
p r, r.first.upcase
