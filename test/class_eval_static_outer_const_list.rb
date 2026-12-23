# A string class_eval in a loop over a list constant that a module around
# the class writes, in an earlier reopening, and in a `class << self` body.
module Web
  METHODS_WITH_QUERY = %w[get head delete trace].freeze
  METHODS_WITH_BODY = %w[post put patch]
end

module Web
  class Connection
    def run_request(method, url, body, headers)
      req = [method, url, body, headers]
      yield req if block_given?
      req
    end

    METHODS_WITH_QUERY.each do |method|
      class_eval <<-RUBY, __FILE__, __LINE__ + 1
        def #{method}(url = nil, params = nil, headers = nil)
          run_request(:#{method}, url, nil, headers) do |request|
            request << params if params
            yield request if block_given?
          end
        end
      RUBY
    end

    METHODS_WITH_BODY.each do |method|
      class_eval <<-RUBY, __FILE__, __LINE__ + 1
        def #{method}(url = nil, body = nil, headers = nil, &block)
          run_request(:#{method}, url, body, headers, &block)
        end
      RUBY
    end
  end

  class << self
    def default_connection = @default_connection ||= Connection.new

    METHODS_WITH_QUERY.each do |method|
      class_eval <<-RUBY, __FILE__, __LINE__ + 1
        # Delegates #{method} to the default connection.
        def #{method}(url = nil, params = nil, headers = nil, &block)
          default_connection.#{method}(url, params, headers, &block)
        end
      RUBY
    end
  end
end

c = Web::Connection.new
p c.get("/a")
p c.head("/b", { q: 1 }, { "h" => "v" })
p c.delete("/c") { |r| r << :seen }
p c.trace
p c.post("/d", "body")
p c.put("/e", "x", {}) { |r| r << :blk }
p c.patch
p Web.get("/f", { z: 2 })
p Web.delete("/g") { |r| r << :top }
p Web.respond_to?(:trace), Web.respond_to?(:post)
p Web::Connection.instance_methods(false).sort
p Web.singleton_methods.sort
p Web::METHODS_WITH_QUERY.frozen?, Web::METHODS_WITH_QUERY.map(&:to_sym)
p Web::Connection.instance_method(:head).source_location[1]
