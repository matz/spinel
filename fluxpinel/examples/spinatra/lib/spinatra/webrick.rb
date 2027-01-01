# spinatra/webrick -- a WEBrick server for an app.
#
#   require_relative "lib/spinatra/webrick"
#
#   server = Spinatra.server(Site, 9292)
#   server.start
#
# The server listens on 127.0.0.1 only. It gives the verb, the path and
# the query of each request to the app. The query is the one of the URL
# and then the body of the request.

require "webrick"
require_relative "../spinatra"

module Spinatra
  # The servlet of an app. It has its own `service`, so each verb
  # reaches the app: a servlet of `mount_proc` answers 405 to DELETE.
  class Servlet < WEBrick::HTTPServlet::AbstractServlet
    def initialize(app)
      @app = app
    end

    # one servlet answers each request
    def get_instance(server, *options) = self

    def service(request, response)
      parts = [request.query_string.to_s, request.body.to_s]
      query = parts.reject { |part| part.empty? }.join("&")
      status, headers, body = @app.call(request.request_method, request.path, query)
      response.status = status
      headers.each { |key, value| response[key] = value }
      response.body = body
    end
  end

  # a WEBrick server that gives each request to the app
  def self.server(app, port)
    server = WEBrick::HTTPServer.new(BindAddress: "127.0.0.1", Port: port,
                                     Logger: WEBrick::Log.new($stderr, WEBrick::Log::WARN),
                                     AccessLog: [])
    server.mount("/", Servlet.new(app))
    server
  end
end
