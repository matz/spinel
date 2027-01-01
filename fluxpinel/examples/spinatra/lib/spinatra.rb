# spinatra.rb -- a small web framework in the form of Sinatra.
#
# An app is a subclass of Spinatra::Base. Its class body names the routes,
# the filters and the handlers, each with a block. A request makes one
# object of the app, and each block runs with that object as self:
#
#   class Blog < Spinatra::Base
#     before { content_type "text/plain" }
#     get("/posts/:id") { "post #{params["id"]}" }
#     not_found { "no page #{request_path}" }
#   end
#
#   status, headers, body = Blog.call("GET", "/posts/7")
#
# This file has no socket. Blog.call takes the verb, the path and the
# query of a request, and answers the status, the headers and the body.
# It takes the body and the content type of the request too:
#
#   Blog.call("POST", "/notes", "", "{}", "application/json")
#
# A subclass of an app has the routes, the filters and the handlers of its
# parents too. Its own routes and handlers come first, and the filters of
# a parent run first.

require "uri"

module Spinatra
  # A route or a filter: the verb, the pattern of the path with the names
  # of its parameters, and the block.
  class Route
    attr_reader :verb, :keys, :block

    def initialize(verb, path, block)
      @verb = verb
      @keys = []
      parts = path.split("/").map do |part|
        if part.start_with?(":")
          @keys << part[1..]
          "([^/]+)"
        elsif part == "*"
          @keys << "splat"
          "(.*)"
        else
          Regexp.escape(part)
        end
      end
      source = parts.join("/")
      source = "/" if source.empty?
      @pattern = Regexp.new("\\A#{source}\\z")
      @block = block
    end

    # the parameters of the path, or nil when the path is another one
    def match(path)
      m = @pattern.match(path)
      return nil unless m
      found = {}
      @keys.each_with_index { |key, i| found[key] = m[i + 1] }
      found
    end
  end

  # The body of a request. `read` answers the text one time, as an IO
  # does, and `rewind` makes the next `read` answer it again.
  class Body
    def initialize(text)
      @text = text
      @done = false
    end

    def read
      return "" if @done
      @done = true
      @text
    end

    def rewind
      @done = false
      0
    end
  end

  # the request, as a block of the app reads it with `request`
  class Request
    attr_reader :request_method, :path_info, :query_string, :content_type, :body

    def initialize(verb, path, query, body, type)
      @request_method = verb
      @path_info = path
      @query_string = query
      @body = Body.new(body)
      @content_type = type
    end

    def path = @path_info

    # a body with the pairs of a form, which go in params
    def form?
      @content_type.split(";").first.to_s.strip.downcase == "application/x-www-form-urlencoded"
    end
  end

  class NotFound < StandardError; end

  class Base
    # Each table has a row for each app, Base included. @@chains has the
    # app and its parents, the app first.
    @@chains = { self => [self] }
    @@routes = { self => [] }
    @@befores = { self => [] }
    @@afters = { self => [] }
    @@errors = { self => {} }
    @@missing = {}

    def self.inherited(app)
      super
      @@chains[app] = [app] + @@chains[self]
      @@routes[app] = []
      @@befores[app] = []
      @@afters[app] = []
      @@errors[app] = {}
    end

    def self.get(path, &block) = route("GET", path, &block)
    def self.post(path, &block) = route("POST", path, &block)
    def self.put(path, &block) = route("PUT", path, &block)
    def self.delete(path, &block) = route("DELETE", path, &block)

    def self.route(verb, path, &block)
      @@routes[self] << Route.new(verb, path, block)
    end

    def self.before(path = "*", &block) = @@befores[self] << Route.new("", path, block)
    def self.after(path = "*", &block) = @@afters[self] << Route.new("", path, block)
    def self.not_found(&block) = @@missing[self] = block
    def self.error(klass, &block) = @@errors[self][klass] = block

    # the defs of the block become methods of the app, for each block of it
    def self.helpers(&block)
      class_eval(&block) if block
      self
    end

    def self.chain = @@chains[self]
    def self.own_routes = @@routes[self]
    def self.own_befores = @@befores[self]
    def self.own_afters = @@afters[self]
    def self.own_errors = @@errors[self]
    def self.own_missing = @@missing[self]

    # one request: the status, the headers and the body
    def self.call(verb, path, query = "", body = "", type = "")
      new(verb, path, query, body, type).answer
    end

    attr_reader :params, :request, :request_verb, :request_path

    # the headers of the answer, after it adds those of the argument
    def headers(more = nil)
      more.each { |key, value| @headers[key.to_s] = value.to_s } if more
      @headers
    end

    def initialize(verb, path, query, body, type)
      @request = Request.new(verb, path, query, body, type)
      @request_verb = verb
      @request_path = path
      # the keys are Strings; params[:id] reads params["id"]
      @params = Hash.new { |hash, key| key.is_a?(Symbol) ? hash[key.to_s] : nil }
      @status = 200
      @headers = { "content-type" => "text/html" }
      @body = ""
      # the pairs of the query, and then those of a form in the body
      @query_ok = read_query(query) && (!@request.form? || read_query(body))
    end

    def status(code = nil)
      @status = code if code
      @status
    end

    def body(text = nil)
      @body = text if text
      @body
    end

    def content_type(type) = @headers["content-type"] = type

    def redirect(to)
      @status = 302
      @headers["location"] = to
      throw :halt, nil
    end

    # ends the block with what the app has set, or with the arguments:
    # a status, a body, or the two
    def halt(first = nil, second = nil)
      if first.is_a?(Integer)
        @status = first
        @body = second.to_s unless second.nil?
      elsif !first.nil?
        @body = first.to_s
      end
      throw :halt, nil
    end

    # leaves the route, and the next one that matches takes the request
    def pass = throw(:pass, nil)

    # ends the block with the status 404
    def not_found = halt(404)

    # The after filters run for each request, also after a handler of
    # not_found or error.
    def answer
      return [400, @headers, "<h1>Bad Request</h1>"] unless @query_ok
      guard do
        filters(true)
        dispatch
      end
      guard do
        filters(false)
        nil
      end
      [@status, @headers, @body]
    end

    private

    # Puts the pairs of the query in params, with `+` and `%21` decoded.
    # It answers false for a key or a value that URI does not decode.
    def read_query(query)
      query.split("&").each do |pair|
        key, value = pair.split("=", 2)
        next if key.nil? || key.empty?
        @params[URI.decode_www_form_component(key)] = URI.decode_www_form_component(value.to_s)
      end
      true
    rescue ArgumentError
      false
    end

    # runs the block with halt, and takes the value that it answers
    def invoke
      take(catch(:halt) { yield })
    end

    # The value of a block. A String is the body, and an Integer is the
    # status. An Array is the status, then the headers (not mandatory),
    # then the body. An Array with no status is the body.
    def take(value)
      if value.is_a?(Integer)
        @status = value
      elsif value.is_a?(Array) && value.first.is_a?(Integer)
        @status = value.first
        headers(value[1]) if value.size == 3
        take_body(value.last) if value.size > 1
      else
        take_body(value)
      end
    end

    # the parts of an Array are the body; nil keeps the body
    def take_body(value)
      return if value.nil?
      @body = value.is_a?(Array) ? value.join : value.to_s
    end

    # invoke, with the handlers of not_found and error
    def guard(&block)
      invoke(&block)
    rescue NotFound
      @status = 404
      handler = missing_handler
      if handler
        invoke { instance_exec(&handler) }
      else
        @body = "<h1>Not Found</h1>"
      end
    rescue StandardError => e
      handler = handler_of(e)
      raise unless handler
      @status = 500
      invoke { instance_exec(e, &handler) }
    end

    # the before filters (the ones of a parent first), or the after ones
    def filters(before)
      self.class.chain.reverse_each do |app|
        (before ? app.own_befores : app.own_afters).each do |filter|
          found = filter.match(@request_path)
          next unless found
          found.each { |key, value| @params[key] = value }
          instance_exec(&filter.block)
        end
      end
    end

    # the first route that matches and does not pass
    def dispatch
      self.class.chain.each do |app|
        app.own_routes.each do |route|
          next unless route.verb == @request_verb
          found = route.match(@request_path)
          next unless found
          found.each { |key, value| @params[key] = value }
          passed = true
          text = catch(:pass) do
            value = instance_exec(&route.block)
            passed = false
            value
          end
          return text unless passed
        end
      end
      raise NotFound
    end

    def missing_handler
      self.class.chain.each do |app|
        handler = app.own_missing
        return handler if handler
      end
      nil
    end

    # the handler of the class of the exception in the app or a parent,
    # then the one of a superclass of the exception
    def handler_of(error)
      klass = error.class
      while klass
        self.class.chain.each do |app|
          table = app.own_errors
          return table[klass] if table.key?(klass)
        end
        klass = klass.superclass
      end
      nil
    end
  end
end
