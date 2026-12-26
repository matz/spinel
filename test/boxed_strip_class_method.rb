# A String method on a boxed receiver, beside a module's class method of the
# same name with another arity and answer, which nothing calls: the local the
# call fills is boxed, so the String goes into it boxed.
require "json"

module Endpoint
  module_function

  def parse(spec)
    return parse_url(spec) if spec.is_a?(String)
  end

  def parse_url(url)
    str = url.strip
  end

  def parse_array(arr)
  end
end

class Link
  attr_reader :endpoint

  def initialize(host, endpoint: nil)
    @endpoint = Endpoint.parse(endpoint)
  end
end

module Markup
  SPACE = [1, 2].freeze

  def self.strip(units, entities)
    [units, entities]
  end
end

module Suite
  def self.test(name)
    puts name
    yield
  end
end

Suite.test("boxed strip") do
  p Link.new("local").endpoint
end
