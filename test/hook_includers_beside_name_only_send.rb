# A send of a name alone on an object (`request.send(method)`, Journey's
# route constraints) beside a mixin hook's include: with nothing handed to
# it, it mixes no module in, so the hook's includers stay the ones the
# class bodies name
module Level
  def level = :info
end

module Silence
  def self.included(base)
    base.class_eval do
      include Level unless include?(Level)
    end
  end
end

class Logger
  include Silence
end

Request = Struct.new(:verb, :path)

def matches?(request, constraints) = constraints.all? { |m, v| request.send(m) == v }

p matches?(Request.new("GET", "/a"), { verb: "GET" })

class Table < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)

  def store_name(k, v) = regular_writer(k.to_s, v)
end

t = Table.new
t.store_name(:a, 1)
p t
p Logger.new.level
