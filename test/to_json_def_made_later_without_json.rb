# to_json is a method of the json library: without it, a def one of the program's methods makes on Object
# answers from its run on.
class Foo; end
class Own; def to_json(*a) = "own"; end
module Kerneled; def to_json = 1; end
def later
  Object.module_eval do
    def to_json(*a) = "m"
  end
end
def dyn(v, n) = v.respond_to?(n)
def dynp(v, n) = v.respond_to?(n, true)
def lit(v) = v.respond_to?(:to_json)
def call(v) = v.to_json
VALUES = [5, 5r, Foo.new, "s", :a, nil, Object.new, Time.at(0), Foo, 1..2, Own.new, true, 1.5, [1], {1=>2}, 2i]
name = [:to_json, :x][0]
VALUES.map { |v| p [v.class, dyn(v, name), dynp(v, name), lit(v), (call(v) rescue $!.class)] }
p 5.respond_to?(:to_json), Foo.new.respond_to?(:to_json), "s".respond_to?(:to_json)
later
VALUES.map { |v| p [v.class, dyn(v, name), dynp(v, name), lit(v), (call(v) rescue $!.class)] }
p 5.respond_to?(:to_json), Foo.new.respond_to?(:to_json), "s".respond_to?(:to_json)
